#include "Object/Bullet/BulletManager.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <Windows.h>

#include "Collision/CollisionGeometry.h"
#include "Collision/CollisionSystem.h"
#include "Collision/HitInfo.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Graphics/Particles/ParticleManager.h"

#include "Object/Character/CharacterBase.h"
#include "Graphics/Bullets/BulletStyleLoader.h"

using namespace DirectX::SimpleMath;

std::shared_ptr<BulletManager> BulletManager::GetInstance()
{
    static const std::shared_ptr<BulletManager> instance = std::shared_ptr<BulletManager>(new BulletManager());
    return instance;
}

// ParticleEffect の完全な型が必要なため、生成と破棄はこのファイルで行う。
BulletManager::BulletManager() = default;

BulletManager::~BulletManager() = default;

// ===== 準備 =====

bool BulletManager::Initialize(std::string& error)
{
    std::vector<BulletStyleSettings> styles;
    std::vector<ParticleEffectData> hitEffects;
    if (!BulletStyleLoader::Load(styles, error))
    {
        return false;
    }
    hitEffects.resize(styles.size());
    for (std::size_t i = 0; i < styles.size(); ++i)
    {
        if (styles[i].HitEffect.empty())
        {
            continue;
        }
        if (!ParticleEffectLoader::Load(styles[i].HitEffect, hitEffects[i], error))
        {
            error = std::string(BulletStyleLoader::kPath) + ".styles." + styles[i].Name + ".hitEffect: " + error;
            return false;
        }
    }
    BulletRenderer renderer;
    if (!renderer.Initialize(styles, error)) return false;

    m_Renderer = std::move(renderer);
    m_Styles = std::move(styles);
    m_HitEffectData = std::move(hitEffects);
    m_HitEffects.clear();
    m_HitEffects.resize(m_Styles.size());
    return true;
}

// ===== 毎フレーム =====

void BulletManager::Update(float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f || m_Bullets.empty()) return;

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
                EmitHitEffect(bullet.StyleIndex, bullet.Pose.GetWorldPosition(), MakeBounceDirection(bullet.Velocity), Vector3::Zero);
            }
            continue;
        }
        CollisionSystem::SweptAttack sweep;
        sweep.Id = bullet.AttackId;
        sweep.Path = trace;
        sweep.Radius = bullet.GetWorldRadius();
        sweep.IsHitStage = isHitStage;
        sweep.StageT = stageT;
        sweep.Attack = bullet.Attack;
        sweep.CanHit = [faction = bullet.Faction, ignored = bullet.JustEvadedTargets](const ObjectBase& object, const Collider& shape)
        {
            const CharacterBase* target = dynamic_cast<const CharacterBase*>(&object);
            if (!target || !target->IsAlive() || !IsHostile(faction, target->GetFaction())) return false;

            const std::vector<Bullet::EvadedTarget>::const_iterator found = std::ranges::find(ignored, object.GetId(), &Bullet::EvadedTarget::ObjectId);
            if (found != ignored.end())
            {
                return shape.type == ColliderType::Hurtbox && !found->IsDamageIgnored;
            }
            return shape.type == ColliderType::Hurtbox || shape.type == ColliderType::Sensor;
        };
        sweep.OnHit = [this, id = bullet.AttackId, velocity = bullet.Velocity](const CollisionEvent& event)
        {
            Bullet* current = FindBullet(id);
            if (!current) return;

            if (event.OtherCollider.type == ColliderType::Sensor)
            {
                return;
            }
            const std::vector<Bullet::EvadedTarget>::const_iterator found = std::ranges::find(current->JustEvadedTargets, event.OtherObjectId, &Bullet::EvadedTarget::ObjectId);
            if (found != current->JustEvadedTargets.end() && found->IsDamageIgnored) return;
            CharacterBase* target = dynamic_cast<CharacterBase*>(event.Other);
            Vector3 knockbackVelocity = Vector3::Zero;
            if (target)
            {
                target->TakeHit({event.OwnCollider.Attack, velocity});
                knockbackVelocity = target->GetMovement().GetKnockbackVelocity();
            }
            current->Pose.SetWorldPosition(event.OwnCollider.sphere.Center);
            current->RemainingSeconds = 0.0f;
            current->IsCharacterHit = true;
            // 効果は相手の体の中心軸から、当たった側へ外向きに出す。
            const HitEffectPlacement placement = PlaceHitEffect(event.OtherCollider, current->Pose.GetWorldPosition(), MakeBounceDirection(velocity));
            EmitHitEffect(current->StyleIndex, placement.Position, placement.Direction, knockbackVelocity);
        };
        // 地形の命中は、手前のキャラクターへの命中が無かった場合だけ特效を出す。
        sweep.OnComplete = [this, id = bullet.AttackId, isHitStage]
        {
            if (!isHitStage) return;

            if (const Bullet* current = FindBullet(id); current && !current->IsCharacterHit)
            {
                EmitHitEffect(current->StyleIndex, current->Pose.GetWorldPosition(), MakeBounceDirection(current->Velocity), Vector3::Zero);
            }
        };
        CollisionSystem::GetInstance()->SubmitSweptAttack(std::move(sweep));
    }
}

void BulletManager::DrawOpaque()
{
    if (m_Bullets.empty()) return;

    CollectInstances(BulletBlendMode::Opaque);
    m_Renderer.Draw(m_Instances, BulletBlendMode::Opaque);
}

void BulletManager::DrawTranslucent()
{
    if (m_Bullets.empty()) return;

    // 加算は順序に依存しない。
    CollectInstances(BulletBlendMode::IsAdditive);
    m_Renderer.Draw(m_Instances, BulletBlendMode::IsAdditive);
    // 半透明は奥から手前の順で重ねる。
    CollectInstances(BulletBlendMode::Alpha);
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    const Vector3 camera = renderer->GetCameraPosition();
    std::sort(m_Instances.begin(), m_Instances.end(),
        [&camera](const BulletInstanceData& a, const BulletInstanceData& b)
        {
            return Vector3::DistanceSquared(a.Position, camera) > Vector3::DistanceSquared(b.Position, camera);
        });
    m_Renderer.Draw(m_Instances, BulletBlendMode::Alpha);
}

// ===== 終了 =====

void BulletManager::Shutdown()
{
    Clear();
    m_Styles.clear();
    m_HitEffectData.clear();
    m_HitEffects.clear();
    m_Renderer.Shutdown();
}

void BulletManager::Clear()
{
    m_Bullets.clear();
    m_Instances.clear();
    // 発射済みの粒子は ParticleManager が扱う。発射元だけを捨てる。
    for (std::unique_ptr<ParticleEffect>& effect : m_HitEffects)
    {
        effect.reset();
    }
}

void BulletManager::EndFrame()
{
    std::erase_if(m_Bullets, [](const Bullet& bullet) { return bullet.RemainingSeconds <= 0.0f; });
}

// ===== 細部 =====

std::optional<std::uint32_t> BulletManager::FindStyle(const std::string& name) const
{
    const std::vector<BulletStyleSettings>::const_iterator found = std::find_if(m_Styles.begin(), m_Styles.end(),
        [&name](const BulletStyleSettings& style) { return style.Name == name; });
    if (found == m_Styles.end()) return std::nullopt;

    return static_cast<std::uint32_t>(std::distance(m_Styles.begin(), found));
}

void BulletManager::Spawn(const Bullet& bullet)
{
    const Vector3 position = bullet.Pose.GetWorldPosition();
    const bool isFinite = std::isfinite(position.x) && std::isfinite(position.y) &&
        std::isfinite(position.z) && std::isfinite(bullet.Velocity.x) &&
        std::isfinite(bullet.Velocity.y) && std::isfinite(bullet.Velocity.z);
    if (!isFinite || !(bullet.RemainingSeconds > 0.0f) || !(bullet.Radius > 0.0f) ||
        bullet.StyleIndex >= m_Styles.size()) return;
    // 同時に撃った弾の模様が揃わないよう、流れの開始位置をずらす。
    std::uniform_real_distribution<float> offset(0.0f, 100.0f);
    Bullet spawned = bullet;
    spawned.AnimationTime = offset(m_Random);
    spawned.AttackId = Collider{}.GetId();
    spawned.JustEvadedTargets.clear();
    m_Bullets.push_back(spawned);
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

void BulletManager::RecordJustEvade(ColliderId attackId, std::uint64_t targetId, bool isDamageIgnored)
{
    if (Bullet* bullet = FindBullet(attackId))
    {
        bullet->JustEvadedTargets.push_back({targetId, isDamageIgnored});
    }
}

void BulletManager::EmitHitEffect(std::uint32_t styleIndex, const Vector3& position, const Vector3& direction,
    const Vector3& inheritedVelocity)
{
    if (styleIndex >= m_HitEffectData.size() || styleIndex >= m_HitEffects.size() ||
        m_HitEffectData[styleIndex].Emitters.empty()) return;
    std::unique_ptr<ParticleEffect>& effect = m_HitEffects[styleIndex];
    if (!effect)
    {
        // 作成に失敗した発射元も残し、同じ場面で作り直しと報告を繰り返さない。
        effect = std::make_unique<ParticleEffect>();
        std::string error;
        if (!effect->Initialize(m_HitEffectData[styleIndex], error))
        {
            OutputDebugStringA(("Bullet hit effect: " + error + "\n").c_str());
        }
    }
    effect->SetDirection(direction);
    effect->SetVelocity(inheritedVelocity);
    effect->EmitAt(position);
}

void BulletManager::CollectInstances(BulletBlendMode blendMode)
{
    m_Instances.clear();
    for (const Bullet& bullet : m_Bullets)
    {
        if (m_Styles[bullet.StyleIndex].BlendMode != blendMode)
        {
            continue;
        }
        BulletInstanceData instance;
        instance.Position = bullet.Pose.GetWorldPosition();
        instance.Radius = bullet.GetWorldRadius();
        instance.StyleIndex = bullet.StyleIndex;
        instance.Intensity = bullet.Intensity;
        instance.AnimationTime = bullet.AnimationTime;
        m_Instances.push_back(instance);
    }
}
