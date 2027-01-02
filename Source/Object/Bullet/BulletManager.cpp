#include "Object/Bullet/BulletManager.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <Windows.h>

#include "Collision/CollisionGeometry.h"
#include "Collision/CollisionSystem.h"
#include "Collision/HitInfo.h"

#include "Audio/SoundManager.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Graphics/Particles/ParticleManager.h"

#include "Object/Character/CharacterBase.h"
#include "Object/Bullet/BulletLibrary.h"

using namespace DirectX::SimpleMath;

BulletManager::BulletManager(BulletLibrary& library)
    : m_Library(library)
{
}

BulletManager::~BulletManager() = default;

// ===== 毎フレーム =====

void BulletManager::Update(float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f || m_Bullets.empty()) return;

    // 読み直しで消えた種類の弾は回収する。
    std::erase_if(m_Bullets, [](const Bullet& bullet) { return !bullet.Type->Appearance->IsAvailable; });

    for (Bullet& bullet : m_Bullets)
    {
        const float seconds = std::min(deltaTime, std::max(bullet.RemainingSeconds, 0.0f));
        if (seconds <= 0.0f)
        {
            continue;
        }
        const Vector3 start = bullet.Pose.GetWorldPosition();
        const Segment trace{start, start + bullet.Velocity * seconds};
        float stageT = 1.0f;
        const bool isHitStage = CollisionSystem::GetInstance()->RaycastStage(trace, stageT);
        bullet.Pose.SetWorldPosition(Vector3::Lerp(trace.StartPoint, trace.EndPoint, isHitStage ? stageT : 1.0f));
        bullet.RemainingSeconds = isHitStage ? 0.0f : bullet.RemainingSeconds - seconds;
        bullet.AnimationTime += seconds;
        if (!bullet.Attack.IsValid() || bullet.Faction == CharacterBase::Faction::Neutral)
        {
            // 命中判定を提出しない弾は、地形の命中特效をここで出す。
            if (isHitStage)
            {
                EmitHitEffect(*bullet.Type, bullet.Pose.GetWorldPosition(), MakeBounceDirection(bullet.Velocity), Vector3::Zero);
            }
            continue;
        }
        CollisionSystem::SweptAttack sweep;
        sweep.Id = bullet.AttackId;
        sweep.ShooterId = bullet.ShooterId;
        sweep.Path = trace;
        sweep.Radius = bullet.GetWorldRadius();
        sweep.IsHitStage = isHitStage;
        sweep.StageT = stageT;
        sweep.Attack = bullet.Attack;
        sweep.CanHit = [faction = bullet.Faction, canEvade = bullet.Type->CanTriggerJustEvade](const ObjectBase& object, const Collider& shape)
        {
            const CharacterBase* target = dynamic_cast<const CharacterBase*>(&object);
            if (!target || !target->IsAlive() || !IsHostile(faction, target->GetFaction())) return false;

            return shape.type == ColliderType::Hurtbox || (canEvade && shape.type == ColliderType::Sensor);
        };
        sweep.OnHit = [this, id = bullet.AttackId, velocity = bullet.Velocity](const CollisionEvent& event)
        {
            Bullet* current = FindBullet(id);
            if (!current) return;

            if (event.OtherCollider.type == ColliderType::Sensor)
            {
                // ジャスト回避した弾は通り抜け、ジャストパリィで弾いた弾は消える。
                const CharacterBase* evader = dynamic_cast<const CharacterBase*>(event.Other);
                if (evader && evader->IsBulletBlocked())
                {
                    current->RemainingSeconds = 0.0f;
                    current->IsCharacterHit = true;
                }
                return;
            }
            const Vector3 impact = event.OwnCollider.sphere.Center;
            const std::shared_ptr<BulletType> type = current->Type;
            current->Pose.SetWorldPosition(impact);
            current->RemainingSeconds = 0.0f;
            current->IsCharacterHit = true;

            CharacterBase* target = dynamic_cast<CharacterBase*>(event.Other);
            Vector3 knockbackVelocity = Vector3::Zero;
            if (target)
            {
                target->TakeHit({event.OwnCollider.Attack, velocity, event.OwnCollider.ShooterId});
                knockbackVelocity = target->GetMovement().GetKnockbackVelocity();
                if (!type->HitSound.empty())
                {
                    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
                    {
                        sounds->PlayOneShot(type->HitSound);
                    }
                }
            }
            const HitEffectPlacement placement = PlaceHitEffect(event.OtherCollider, impact, MakeBounceDirection(velocity));
            EmitHitEffect(*type, placement.Position, placement.Direction, knockbackVelocity);
        };
        // 地形の命中は、手前のキャラクターへの命中が無かった場合だけ特效を出す。
        sweep.OnComplete = [this, id = bullet.AttackId, isHitStage]
        {
            if (!isHitStage) return;

            if (const Bullet* current = FindBullet(id); current && !current->IsCharacterHit)
            {
                EmitHitEffect(*current->Type, current->Pose.GetWorldPosition(), MakeBounceDirection(current->Velocity), Vector3::Zero);
            }
        };
        CollisionSystem::GetInstance()->SubmitSweptAttack(std::move(sweep));
    }
}

void BulletManager::DrawOpaque()
{
    m_Library.DrawOpaque(MakeDrawItems());
}

void BulletManager::DrawTranslucent()
{
    m_Library.DrawTranslucent(MakeDrawItems());
}

// ===== 終了 =====

void BulletManager::EndFrame()
{
    std::erase_if(m_Bullets, [](const Bullet& bullet) { return bullet.RemainingSeconds <= 0.0f; });
}

// ===== 細部 =====

std::shared_ptr<BulletType> BulletManager::FindStyle(const std::string& name) const
{
    return m_Library.FindStyle(name);
}

bool BulletManager::Spawn(const Bullet& bullet)
{
    const Vector3 position = bullet.Pose.GetWorldPosition();
    const bool isFinite = std::isfinite(position.x) && std::isfinite(position.y) &&
        std::isfinite(position.z) && std::isfinite(bullet.Velocity.x) &&
        std::isfinite(bullet.Velocity.y) && std::isfinite(bullet.Velocity.z);
    if (!bullet.Type || !bullet.Type->Appearance || !bullet.Type->Appearance->IsAvailable) return false;
    if (!isFinite || !std::isfinite(bullet.RemainingSeconds) || !std::isfinite(bullet.Radius)) return false;
    if (bullet.RemainingSeconds <= 0.0f || bullet.Radius <= 0.0f) return false;
    // 同時に撃った弾の模様が揃わないよう、流れの開始位置をずらす。
    Bullet spawned = bullet;
    if (!bullet.Type->Appearance->Model)
    {
        std::uniform_real_distribution<float> offset(0.0f, 100.0f);
        spawned.AnimationTime = offset(m_Random);
    }
    spawned.IsCharacterHit = false;
    spawned.AttackId = Collider{}.GetId();
    m_Bullets.push_back(std::move(spawned));
    return true;
}

std::span<const BulletDrawItem> BulletManager::MakeDrawItems()
{
    m_DrawItems.clear();
    for (const Bullet& bullet : m_Bullets)
    {
        const Transform pose = bullet.Pose.GetWorldTransform();
        BulletDrawItem item;
        item.Appearance = bullet.Type->Appearance.get();
        item.Position = pose.GetPosition();
        item.Rotation = pose.GetRotationMatrix();
        item.Radius = bullet.GetWorldRadius();
        item.CameraInteraction = bullet.CameraInteraction;
        item.Intensity = bullet.Intensity;
        item.AnimationTime = bullet.AnimationTime;
        m_DrawItems.push_back(item);
    }
    return m_DrawItems;
}

Bullet* BulletManager::FindBullet(ColliderId id)
{
    const std::vector<Bullet>::iterator found = std::find_if(m_Bullets.begin(), m_Bullets.end(), [id](const Bullet& bullet) { return bullet.AttackId == id; });
    if (found != m_Bullets.end())
    {
        return &*found;
    }
    return nullptr;
}

void BulletManager::EmitHitEffect(BulletType& type, const Vector3& position, const Vector3& direction,
    const Vector3& inheritedVelocity)
{
    // 発射元が自分の発射元を持つ種類はそれを使い、共有の種類はこの世界で初回だけ作る。
    if (m_HitEffectRevision != m_Library.GetRevision())
    {
        m_HitEffects.clear();
        m_HitEffectRevision = m_Library.GetRevision();
    }
    std::shared_ptr<ParticleEffect>& effect = type.HitEffect ? type.HitEffect : m_HitEffects[&type];
    if (!effect)
    {
        if (type.HitEffectData.Emitters.empty()) return;
        // 作成に失敗した発射元も残し、同じ場面で作り直しと報告を繰り返さない。
        effect = std::make_shared<ParticleEffect>();
        std::string error;
        if (!effect->Initialize(type.HitEffectData, error))
        {
            OutputDebugStringA(("Bullet hit effect: " + error + "\n").c_str());
        }
    }
    effect->SetDirection(direction);
    effect->SetVelocity(inheritedVelocity);
    effect->EmitAt(position);
}
