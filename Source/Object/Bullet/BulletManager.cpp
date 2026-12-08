#include "Object/Bullet/BulletManager.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include <Windows.h>

#include "Collision/CollisionGeometry.h"
#include "Collision/CollisionSystem.h"
#include "Collision/HitInfo.h"

#include "Audio/SoundManager.h"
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

    std::vector<BulletAppearance> appearances(styles.size());
    for (std::size_t i = 0; i < styles.size(); ++i)
    {
        BulletAppearance& appearance = appearances[i];
        appearance.OrbStyleIndex = static_cast<std::uint32_t>(i);
        appearance.BlendMode = styles[i].BlendMode;
        appearance.IsAvailable = true;
        if (styles[i].IsSphereModel && !BulletRenderer::CreateSphere(appearance, styles[i].CoreColor, styles[i].RimColor, error))
        {
            error = std::string(BulletStyleLoader::kPath) + ".styles." + styles[i].Name + ": " + error;
            return false;
        }
    }
    m_Renderer = std::move(renderer);
    // 編集で並びが変わっても、飛行中の弾は名前で同じ種類を参照し続ける。
    decltype(m_Types) types;
    for (std::size_t i = 0; i < styles.size(); ++i)
    {
        std::shared_ptr<BulletType> type = FindStyle(styles[i].Name);
        if (!type)
        {
            type = std::make_shared<BulletType>();
            type->Appearance = std::make_shared<BulletAppearance>();
        }
        *type->Appearance = std::move(appearances[i]);
        type->CanTriggerJustEvade = true;
        type->HitEffectData = std::move(hitEffects[i]);
        type->HitEffect.reset();
        types.emplace(styles[i].Name, std::move(type));
    }
    for (const auto& [name, type] : m_Types)
    {
        if (!types.contains(name))
        {
            type->Appearance->IsAvailable = false;
            std::erase_if(m_Bullets, [&](const Bullet& bullet) { return bullet.Type->Appearance == type->Appearance; });
        }
    }
    m_Types = std::move(types);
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
                EmitHitEffect(*bullet.Type, bullet.Pose.GetWorldPosition(), MakeBounceDirection(bullet.Velocity), Vector3::Zero);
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
        sweep.CanHit = [faction = bullet.Faction, ignored = bullet.JustEvadedTargets, canEvade = bullet.Type->CanTriggerJustEvade](const ObjectBase& object, const Collider& shape)
        {
            const CharacterBase* target = dynamic_cast<const CharacterBase*>(&object);
            if (!target || !target->IsAlive() || !IsHostile(faction, target->GetFaction())) return false;

            const std::vector<Bullet::EvadedTarget>::const_iterator found = std::ranges::find(ignored, object.GetId(), &Bullet::EvadedTarget::ObjectId);
            if (found != ignored.end())
            {
                return shape.type == ColliderType::Hurtbox && !found->IsDamageIgnored;
            }
            return shape.type == ColliderType::Hurtbox || (canEvade && shape.type == ColliderType::Sensor);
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
            const Vector3 impact = event.OwnCollider.sphere.Center;
            const std::shared_ptr<BulletType> type = current->Type;
            current->Pose.SetWorldPosition(impact);
            current->RemainingSeconds = 0.0f;
            current->IsCharacterHit = true;

            CharacterBase* target = dynamic_cast<CharacterBase*>(event.Other);
            Vector3 knockbackVelocity = Vector3::Zero;
            if (target)
            {
                target->TakeHit({event.OwnCollider.Attack, velocity});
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
    m_Renderer.DrawOpaque(m_Bullets);
}

void BulletManager::DrawTranslucent()
{
    m_Renderer.DrawTranslucent(m_Bullets);
}

// ===== 終了 =====

void BulletManager::Shutdown()
{
    Clear();
    m_Types.clear();
    m_Renderer.Shutdown();
}

void BulletManager::Clear()
{
    m_Bullets.clear();
    // 発射済みの粒子は ParticleManager が扱う。発射元だけを捨てる。
    for (const auto& [name, type] : m_Types)
    {
        type->HitEffect.reset();
    }
}

void BulletManager::EndFrame()
{
    std::erase_if(m_Bullets, [](const Bullet& bullet) { return bullet.RemainingSeconds <= 0.0f; });
}

// ===== 細部 =====

std::shared_ptr<BulletType> BulletManager::FindStyle(const std::string& name) const
{
    const auto found = m_Types.find(name);
    return found == m_Types.end() ? nullptr : found->second;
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
    spawned.JustEvadedTargets.clear();
    m_Bullets.push_back(std::move(spawned));
    return true;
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

void BulletManager::EmitHitEffect(BulletType& type, const Vector3& position, const Vector3& direction,
    const Vector3& inheritedVelocity)
{
    std::shared_ptr<ParticleEffect>& effect = type.HitEffect;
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
