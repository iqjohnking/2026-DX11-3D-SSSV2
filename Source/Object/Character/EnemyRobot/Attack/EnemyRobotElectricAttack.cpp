#include "Object/Character/EnemyRobot/Attack/EnemyRobotElectricAttack.h"

#include <algorithm>
#include <utility>

#include "Audio/SoundManager.h"
#include "Collision/Collider.h"
#include "Collision/HitInfo.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"
#include "Object/Character/GroundAttackWarning.h"
#include "Object/ObjectManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr const char* kDischargeEffect = "RobotElectricDischarge";
}

// ===== 準備 =====

EnemyRobotElectricAttack::EnemyRobotElectricAttack(EnemyRobotBase& owner)
    : m_Owner(owner)
{
    Collider attack;
    attack.type = ColliderType::Hitbox;
    attack.shape = ColliderShape::Sphere;
    attack.IsEnabled = false;
    m_ColliderId = m_Owner.AddCollider(std::move(attack)).GetId();
}

bool EnemyRobotElectricAttack::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    return ParticleEffectLoader::Preload(kDischargeEffect, cancelled, error);
}

bool EnemyRobotElectricAttack::Initialize(const EnemyRobotElectricAttackSettings& settings, std::string& error)
{
    ParticleEffectData discharge;
    if (!ParticleEffectLoader::Load(kDischargeEffect, discharge, error) || !m_DischargeParticles.Initialize(discharge, error)) return false;

    m_Settings = settings;
    return true;
}

bool EnemyRobotElectricAttack::CreateGroundWarning(std::string& error)
{
    // 蓄電の範囲を地面へ出す予告。
    std::shared_ptr<GroundAttackWarning> warning = std::make_shared<GroundAttackWarning>();
    if (!warning->Initialize(m_Owner.weak_from_this(), error)) return false;
    ObjectManager::GetInstance()->Add(warning);
    m_GroundWarning = std::move(warning);
    return true;
}

// ===== 行動層から =====

void EnemyRobotElectricAttack::TickRecovery(float deltaTime)
{
    m_RecoveryRemainingSeconds = std::max(0.0f, m_RecoveryRemainingSeconds - deltaTime);
}

bool EnemyRobotElectricAttack::CanStart() const
{
    if (m_RecoveryRemainingSeconds > 0.0f || m_Settings.TriggerRange <= 0.0f) return false;
    return m_Owner.GetMovement().IsGrounded();
}

void EnemyRobotElectricAttack::Begin(float dischargeEventSeconds)
{
    m_ChargeRemainingSeconds = m_Settings.ChargeSeconds;
    m_DischargeRemainingSeconds = m_ChargeRemainingSeconds + dischargeEventSeconds;
    m_IsCharging = true;
    m_IsDischargeAnimationStarted = false;
    m_HasDischarged = false;
    m_HasPlayedCounterWarning = false;
    m_IsChargeSoundActive = m_ChargeSound.Play("RobotElectricCharge");
}

EnemyRobotElectricAttack::Step EnemyRobotElectricAttack::UpdateTimers(float deltaTime)
{
    if (m_HasDischarged)
    {
        return (m_RecoveryRemainingSeconds <= 0.0f) ? Step::Finished : Step::Recovering;
    }
    m_DischargeRemainingSeconds = std::max(0.0f, m_DischargeRemainingSeconds - deltaTime);
    if (m_IsDischargeAnimationStarted) return Step::Charging;

    m_ChargeRemainingSeconds = std::max(0.0f, m_ChargeRemainingSeconds - deltaTime);
    if (m_ChargeRemainingSeconds > 0.0f) return Step::Charging;

    m_IsDischargeAnimationStarted = true;
    return Step::StartDischarge;
}

bool EnemyRobotElectricAttack::OnDischargeMarker()
{
    if (!m_IsCharging || m_HasDischarged) return false;

    m_HasDischarged = true;
    m_RecoveryRemainingSeconds = m_Settings.RecoverySeconds;
    // 蓄電を完走したので、充電音は最後まで鳴らす。
    m_IsChargeSoundActive = false;
    if (m_GroundWarning)
    {
        m_GroundWarning->Hide();
    }
    if (Collider* attack = m_Owner.FindCollider(m_ColliderId))
    {
        attack->sphere = {m_Owner.GetBodyCenter(), m_Settings.Radius};
        attack->Attack = m_Settings.Attack;
        attack->IsEnabled = true;
        m_ActiveRemainingSeconds = m_Settings.ActiveSeconds;
        m_HasDischargedThisFrame = true;
        m_EvadedTargets.Clear();
        m_HasHit = false;
    }
    m_DischargeParticles.EmitAt(m_Owner.GetWorldPosition());
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->PlayOneShot("RobotElectricDischarge");
    }
    return true;
}

void EnemyRobotElectricAttack::End()
{
    m_IsCharging = false;
    // 蓄電の途中で被弾・死亡・無効化された場合だけ、充電音を止める。
    if (m_IsChargeSoundActive)
    {
        m_ChargeSound.Stop();
        m_IsChargeSoundActive = false;
    }
    if (m_GroundWarning)
    {
        m_GroundWarning->Hide();
    }
}

std::optional<float> EnemyRobotElectricAttack::GetChargeProgress() const
{
    if (!m_IsCharging || m_HasDischarged) return std::nullopt;
    return std::clamp(1.0f - m_ChargeRemainingSeconds / m_Settings.ChargeSeconds, 0.0f, 1.0f);
}

std::optional<float> EnemyRobotElectricAttack::GetSecondsUntilDischarge() const
{
    if (!m_IsCharging || m_HasDischarged) return std::nullopt;
    return m_DischargeRemainingSeconds;
}

// ===== 持ち主から =====

void EnemyRobotElectricAttack::BeginFrame(float deltaTime)
{
    m_HasDischargedThisFrame = false;
    // 放電の判定は activeSeconds の間だけ残す。命中は一回の放電につき一度まで。
    m_ActiveRemainingSeconds = std::max(0.0f, m_ActiveRemainingSeconds - deltaTime);
    if (m_ActiveRemainingSeconds <= 0.0f)
    {
        if (Collider* attack = m_Owner.FindCollider(m_ColliderId))
        {
            attack->IsEnabled = false;
        }
    }
}

void EnemyRobotElectricAttack::UpdatePresentation()
{
    if (!m_HasPlayedCounterWarning)
    {
        if (const std::optional<EnemyBase::CounterWarning> warning = GetCounterWarning())
        {
            m_HasPlayedCounterWarning = true;
            if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
            {
                sounds->PlayOneShot((warning->Type == CounterWarningType::JustParry) ? "JustParryWarning" : "JustEvadeWarning");
            }
        }
    }
    const std::optional<float> chargeProgress = GetChargeProgress();
    if (m_GroundWarning && chargeProgress.has_value())
    {
        m_GroundWarning->Show(m_Owner.GetWorldPosition(), m_Settings.Radius, *chargeProgress, m_Settings.WarningColor);
    }
}

void EnemyRobotElectricAttack::Reset()
{
    m_ActiveRemainingSeconds = 0.0f;
    m_HasDischargedThisFrame = false;
    if (Collider* attack = m_Owner.FindCollider(m_ColliderId))
    {
        attack->IsEnabled = false;
    }
    m_DischargeParticles.ClearParticles();
}

std::optional<EnemyBase::CounterWarning> EnemyRobotElectricAttack::GetCounterWarning() const
{
    const CounterWarningSettings& warning = m_Settings.CounterWarning;
    const std::optional<float> seconds = GetSecondsUntilDischarge();
    if (!m_Owner.IsAlive() || !seconds || *seconds > warning.Seconds) return std::nullopt;
    return EnemyBase::CounterWarning{m_Owner.GetBodyCenter(), 1.0f - *seconds / warning.Seconds, warning.Type};
}

// 回避の出発位置は、精密回避を促す放電が始まったフレームだけ調べる。
bool EnemyRobotElectricAttack::IsJustEvadeStart(ColliderId attackId) const
{
    return m_HasDischargedThisFrame && attackId == m_ColliderId && m_Settings.CounterWarning.Type == CounterWarningType::JustEvade;
}

void EnemyRobotElectricAttack::IgnoreEvadedAttack(ColliderId attackId, std::uint64_t targetId)
{
    if (attackId == m_ColliderId)
    {
        m_EvadedTargets.Add(targetId);
    }
}

void EnemyRobotElectricAttack::ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const
{
    for (std::size_t i = 0; i < events.size(); ++i)
    {
        const CollisionEvent& event = events[i];
        if (event.OwnColliderId != m_ColliderId) continue;

        const CharacterBase* target = dynamic_cast<const CharacterBase*>(event.Other);
        const bool isEvaded = m_EvadedTargets.Contains(event.OtherObjectId);
        if (isEvaded || m_HasHit || !target || !target->IsAlive() || !m_Owner.IsEnemyOf(*target))
        {
            responses[i].IsAccepted = false;
        }
    }
}

void EnemyRobotElectricAttack::OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider,
    const Collider& otherCollider, CharacterBase* target)
{
    if (ownColliderId != m_ColliderId || m_HasHit || m_EvadedTargets.Contains(other.GetId())) return;

    const Collider* attack = m_Owner.FindCollider(m_ColliderId);
    if (!attack || !attack->IsEnabled || !target) return;

    // Hurt が複数あっても、一回の放電でプレイヤーに一度だけ当てる。
    m_HasHit = true;
    const Vector3 direction = otherCollider.GetCenter() - ownCollider.GetCenter();
    target->TakeHit(MakeHitInfo(ownCollider, otherCollider, direction));
}
