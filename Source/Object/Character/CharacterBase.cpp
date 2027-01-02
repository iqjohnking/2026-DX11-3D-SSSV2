#include "Object/Character/CharacterBase.h"

#include <algorithm>
#include <cmath>

#include "Collision/Collider.h"
#include "Collision/HitInfo.h"

// ===== 準備 =====

CharacterBase::CharacterBase(int maxHealth, Faction faction)
    : m_Faction(faction), m_MaxHealth(std::max(1, maxHealth)), m_Health(m_MaxHealth)
{
    RequireUprightTransform();
}

void CharacterBase::ApplyBodyPush(const Vector3& displacement, const StageCollisionData& collision)
{
    if (!IsAlive() || displacement.LengthSquared() <= 1.0e-12f) return;

    const Vector3 previousPosition = GetWorldPosition();
    SetWorldPosition(previousPosition + displacement);
    m_Movement.SyncBodyPosition(*this, collision);
    const Vector3 appliedDisplacement = GetWorldPosition() - previousPosition;
    for (Collider& collider : GetColliders())
    {
        switch (collider.shape)
        {
        case ColliderShape::Capsule:
            collider.capsule.StartPoint += appliedDisplacement;
            collider.capsule.EndPoint += appliedDisplacement;
            break;
        case ColliderShape::Cylinder: collider.cylinder.Center += appliedDisplacement; break;
        case ColliderShape::Sphere: collider.sphere.Center += appliedDisplacement; break;
        default: break;
        }
    }
    OnBodyPushed();
}

// ===== 細部 =====

void CharacterBase::ResetMaxHealth(int maxHealth)
{
    m_MaxHealth = std::max(1, maxHealth);
    m_Health = m_MaxHealth;
}

void CharacterBase::TakeHit(const HitInfo& hit)
{
    // 死亡済みや無効な命中を再処理しない。
    if (!IsAlive() || !hit.Attack.IsValid()) return;

    const std::optional<int> guardedDamage = GuardHit(hit);
    const int damage = guardedDamage.value_or(hit.Attack.Damage);
    const bool isSurvived = (m_Health - damage) > 0;
    if (guardedDamage && isSurvived)
    {
        m_Health -= damage;
        return;
    }
    ApplyHitReaction(hit, isSurvived);
    m_Health = std::max(0, m_Health - damage);
    // 撃破した一撃も含め、有効な命中ごとに外部の受け手へ通知する。
    if (m_HitListener)
    {
        m_HitListener(*this, hit);
    }
    if (!isSurvived)
    {
        OnDeath();
    }
}

void CharacterBase::Kill()
{
    if (!IsAlive()) return;

    m_Health = 0;
    OnDeath();
}

void CharacterBase::StartLift(HitStrength strength, float height, float riseSeconds, float holdSeconds)
{
    if (GetHitReaction(strength, GetHitWeight()) != HitReaction::Launch) return;

    m_Movement.StartLift(height, riseSeconds, holdSeconds);
    OnMovedByAttack();
}

void CharacterBase::StartPull(HitStrength strength, const Vector3& displacement, float seconds)
{
    if (GetHitReaction(strength, GetHitWeight()) != HitReaction::Launch) return;

    m_Movement.StartPull(displacement, seconds);
    OnMovedByAttack();
}

void CharacterBase::ApplyHitReaction(const HitInfo& hit, bool)
{
    const AttackSettings& attack = hit.Attack;
    const HitReaction reaction = GetHitReaction(attack.Strength, GetHitWeight());
    if (reaction == HitReaction::None) return;

    Vector3 direction(hit.Direction.x, 0.0f, hit.Direction.z);
    if (!std::isfinite(direction.x) || !std::isfinite(direction.z) ||
        direction.LengthSquared() <= 1.0e-6f) return;
    direction.Normalize();
    // 動く距離は攻撃が決める。足が地面から離れるのは Launch の時だけ。
    Vector3 velocity = direction * attack.KnockbackSpeed;
    if (reaction == HitReaction::Launch)
    {
        velocity.y = attack.LaunchSpeed;
    }
    if (velocity == Vector3::Zero)
    {
        // その場に留まる攻撃は、モデルの揺れで当たりを見せる。
        m_ShakeDirection = direction;
        m_ShakeDistance = attack.ShakeDistance;
        m_ShakeSeconds = attack.ShakeSeconds;
        m_ShakeRemaining = attack.ShakeSeconds;
    }
    else
    {
        m_ShakeRemaining = 0.0f;
        m_Movement.StartKnockback(velocity, attack.KnockbackSeconds);
    }
    // 空中で受けたら、攻撃が持つ分だけ自分を跳ね上げる。
    if (attack.AirPopUpHeight > 0.0f && !m_Movement.IsGrounded())
    {
        m_Movement.StartPopUp(attack.AirPopUpHeight, attack.AirPopUpSeconds);
    }
    // 叩き落とす攻撃は、水平の吹き飛びと跳ね上がりを真下への速度に置き換える。
    if (attack.AirSlamSpeed > 0.0f && !m_Movement.IsGrounded())
    {
        StopLift();
        m_Movement.StartKnockback(Vector3(0.0f, -attack.AirSlamSpeed, 0.0f), attack.KnockbackSeconds);
    }
}

void CharacterBase::UpdateHitReaction(float deltaTime)
{
    if (std::isfinite(deltaTime) && deltaTime >= 0.0f)
    {
        m_ShakeRemaining = std::max(0.0f, m_ShakeRemaining - deltaTime);
    }
}

DirectX::SimpleMath::Matrix CharacterBase::GetHitModelWorld() const
{
    Vector3 offset = Vector3::Zero;
    if (m_ShakeRemaining > 0.0f && m_ShakeSeconds > 0.0f)
    {
        constexpr float kShakeCycles = 3.0f;
        const float progress = 1.0f - m_ShakeRemaining / m_ShakeSeconds;
        const float wave = std::sin(progress * DirectX::XM_2PI * kShakeCycles);
        offset = m_ShakeDirection * (wave * m_ShakeDistance * (1.0f - progress));
    }
    // 見た目だけをずらし、Transform と当たり判定は移動しない。
    return GetWorldMatrix() * Matrix::CreateTranslation(offset);
}

CharacterBase* CharacterBase::FindHitTarget(ObjectBase& other, const Collider& ownCollider, const Collider& otherCollider) const
{
    if (!IsAlive() || ownCollider.type != ColliderType::Hitbox || otherCollider.type != ColliderType::Hurtbox) return nullptr;

    CharacterBase* target = dynamic_cast<CharacterBase*>(&other);
    return target && target->IsAlive() && IsEnemyOf(*target) ? target : nullptr;
}
