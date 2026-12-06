#include "Object/Character/CharacterBase.h"

#include <algorithm>
#include <cmath>

#include "Collision/Collider.h"
#include "Collision/HitInfo.h"

// ===== 準備 =====

CharacterBase::CharacterBase(int maxHealth, Faction faction)
    : m_Faction(faction), m_MaxHealth(std::max(1, maxHealth)), m_Health(m_MaxHealth)
{
}

void CharacterBase::ApplyBodyPush(const Vector3& displacement, const StageCollisionData& collision)
{
    if (!IsAlive() || displacement.LengthSquared() <= 1.0e-12f) return;

    const Vector3 previousPosition = GetTransform().GetPosition();
    GetTransform().SetPosition(previousPosition + displacement);
    m_Movement.SyncBodyPosition(GetTransform(), collision);
    const Vector3 appliedDisplacement = GetTransform().GetPosition() - previousPosition;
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

    const bool isSurvived = (m_Health - hit.Attack.Damage) > 0;
    ApplyHitReaction(hit, isSurvived);
    m_Health = std::max(0, m_Health - hit.Attack.Damage);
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

void CharacterBase::ApplyHitReaction(const HitInfo& hit, bool isSurvived)
{
    (void)isSurvived;
    Vector3 direction(hit.Direction.x, 0.0f, hit.Direction.z);
    if (!std::isfinite(direction.x) || !std::isfinite(direction.z) ||
        direction.LengthSquared() <= 1.0e-6f) return;
    direction.Normalize();
    const AttackSettings& attack = hit.Attack;
    switch (attack.Strength)
    {
    case HitStrength::None:
        break;
    case HitStrength::Light:
        m_ShakeDirection = direction;
        m_ShakeDistance = attack.ShakeDistance;
        m_ShakeSeconds = attack.ShakeSeconds;
        m_ShakeRemaining = attack.ShakeSeconds;
        break;
    case HitStrength::Medium:
    case HitStrength::Heavy:
    {
        m_ShakeRemaining = 0.0f;
        Vector3 velocity = direction * attack.KnockbackSpeed;
        if (attack.Strength == HitStrength::Heavy)
        {
            velocity.y = attack.LaunchSpeed;
        }
        m_Movement.StartKnockback(velocity, attack.KnockbackSeconds);
        break;
    }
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
    return GetTransform().GetWorldMatrix() * Matrix::CreateTranslation(offset);
}

CharacterBase* CharacterBase::FindHitTarget(ObjectBase& other, const Collider& ownCollider, const Collider& otherCollider) const
{
    if (!IsAlive() || ownCollider.type != ColliderType::Hitbox || otherCollider.type != ColliderType::Hurtbox) return nullptr;

    CharacterBase* target = dynamic_cast<CharacterBase*>(&other);
    return target && target->IsAlive() && IsEnemyOf(*target) ? target : nullptr;
}
