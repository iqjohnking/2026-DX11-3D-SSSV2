#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "Audio/SoundManager.h"
#include "Collision/Collider.h"
#include "Collision/HitInfo.h"
#include "Graphics/Animation/Skeleton.h"
#include "Graphics/Particles/ParticleEffectPresets.h"
#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"
#include "Object/Character/GroundAttackWarning.h"
#include "Object/ObjectManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr const char* kElectricArcEffect = "RobotElectricArc";
    constexpr const char* kElectricChargeEffect = "RobotElectricCharge";
    // 電極の露出部。FBX のスキニング前の座標で指定する。
    constexpr float kElectrodeRootX = 19.0f;
    constexpr float kElectrodeTipX = 53.937f;
    constexpr float kElectrodeCenterZ = -85.0394f;
    constexpr float kElectrodeRadius = 2.95f;
}

// ===== 初期化 =====

EnemyRobotMelee::EnemyRobotMelee(std::weak_ptr<CharacterBase> target)
    : EnemyRobotBase(true), m_ActionController(*this), m_AIController(*this, GetActionController(), std::move(target)),
      m_DischargeParticles(ParticleManager::GetInstance()),
      m_LeftElectricArcs{
          ParticleEmitter(ParticleManager::GetInstance()), ParticleEmitter(ParticleManager::GetInstance()), ParticleEmitter(ParticleManager::GetInstance()), ParticleEmitter(ParticleManager::GetInstance()),
          ParticleEmitter(ParticleManager::GetInstance()), ParticleEmitter(ParticleManager::GetInstance()), ParticleEmitter(ParticleManager::GetInstance()), ParticleEmitter(ParticleManager::GetInstance())},

      m_RightElectricArcs{
          ParticleEmitter(ParticleManager::GetInstance()), ParticleEmitter(ParticleManager::GetInstance()), ParticleEmitter(ParticleManager::GetInstance()), ParticleEmitter(ParticleManager::GetInstance()),
          ParticleEmitter(ParticleManager::GetInstance()), ParticleEmitter(ParticleManager::GetInstance()), ParticleEmitter(ParticleManager::GetInstance()), ParticleEmitter(ParticleManager::GetInstance())},
      m_LeftChargeArc(ParticleManager::GetInstance()), m_RightChargeArc(ParticleManager::GetInstance())
{
    Collider attack;
    attack.kind = ColliderKind::Attack;
    attack.type = ColliderType::Sphere;
    attack.IsEnabled = false;
    m_ElectricAttackColliderId = AddCollider(std::move(attack)).GetId();
}

// ===== 準備 =====

bool EnemyRobotMelee::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    if (!EnemyRobotBase::PreloadResources(true, cancelled, error)) return false;
    if (!ParticleEffectPresets::Preload(kElectricArcEffect, cancelled, error)) return false;
    if (!ParticleEffectPresets::Preload(kElectricChargeEffect, cancelled, error)) return false;
    return ParticleEffectPresets::Preload("RobotElectricDischarge", cancelled, error);
}

bool EnemyRobotMelee::Initialize(std::string& error)
{
    if (!EnemyRobotBase::Initialize(error)) return false;

    UpdateElectricArcs();
    for (std::size_t i = 0; i < kElectricArcsPerRod; ++i)
    {
        m_LeftElectricArcs[i].SetEmissionEnabled(true);
        m_RightElectricArcs[i].SetEmissionEnabled(true);
    }

    // 蓄電の範囲を地面へ出す予告。自分が消えると予告も自分で外れる。
    std::shared_ptr<GroundAttackWarning> warning = std::make_shared<GroundAttackWarning>();
    if (!warning->Initialize(weak_from_this(), error)) return false;
    ObjectManager::GetInstance()->Add(warning);
    m_GroundWarning = std::move(warning);
    return true;
}

void EnemyRobotMelee::SetActive(bool isActive)
{
    EnemyRobotBase::SetActive(isActive);
    const bool canEmit = isActive && IsAlive();
    if (canEmit && m_LeftElectricArcs.front().IsInitialized())
    {
        UpdateElectricArcs();
    }
    for (std::size_t i = 0; i < kElectricArcsPerRod; ++i)
    {
        m_LeftElectricArcs[i].SetEmissionEnabled(canEmit);
        m_RightElectricArcs[i].SetEmissionEnabled(canEmit);
        if (!isActive)
        {
            m_LeftElectricArcs[i].ClearParticles();
            m_RightElectricArcs[i].ClearParticles();
        }
    }
    if (!isActive)
    {
        m_AIController.Reset();
        GetActionController().CancelElectricAttack();
        m_ElectricAttackRemainingSeconds = 0.0f;
        if (Collider* attack = FindCollider(m_ElectricAttackColliderId))
        {
            attack->IsEnabled = false;
        }
        m_DischargeParticles.ClearParticles();
    }
}

// ===== 毎フレーム =====

void EnemyRobotMelee::Update(float deltaTime)
{
    // 放電の判定は activeSeconds の間だけ残す。命中は一回の放電につき一度まで。
    m_ElectricAttackRemainingSeconds = std::max(0.0f, m_ElectricAttackRemainingSeconds - deltaTime);
    if (m_ElectricAttackRemainingSeconds <= 0.0f)
    {
        if (Collider* attack = FindCollider(m_ElectricAttackColliderId))
        {
            attack->IsEnabled = false;
        }
    }
    EnemyRobotBase::Update(deltaTime);
    if (std::isfinite(deltaTime) && deltaTime >= 0.0f && IsAlive())
    {
        UpdateElectricArcs();
    }

    if (!m_HasPlayedCounterWarning)
    {
        if (const std::optional<CounterWarning> warning = GetCounterWarning())
        {
            m_HasPlayedCounterWarning = true;
            if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
            {
                sounds->PlayOneShot((warning->Type == CounterWarningType::JustParry) ? "JustParryWarning" : "JustEvadeWarning");
            }
        }
    }

    const std::optional<float> chargeProgress = GetActionController().GetElectricChargeProgress();
    if (m_GroundWarning && chargeProgress.has_value())
    {
        const EnemyRobotElectricAttackSettings& settings = GetElectricAttackSettings();
        m_GroundWarning->Show(GetTransform().GetPosition(), settings.Radius, *chargeProgress, settings.WarningColor);
    }
}

// ===== 細部 =====

bool EnemyRobotMelee::InitializeModelEffects(const Skeleton& skeleton, std::string& error)
{
    const int leftArmBoneIndex = skeleton.FindBoneIndex("left_arm");
    const int rightArmBoneIndex = skeleton.FindBoneIndex("right_arm");
    if (leftArmBoneIndex < 0 || rightArmBoneIndex < 0)
    {
        error = "Robot electric rods require left_arm and right_arm bones.";
        return false;
    }
    m_LeftArmBoneIndex = static_cast<std::size_t>(leftArmBoneIndex);
    m_RightArmBoneIndex = static_cast<std::size_t>(rightArmBoneIndex);

    ParticleEffectData electricArc;
    if (!ParticleEffectPresets::Load(kElectricArcEffect, electricArc, error)) return false;
    for (std::size_t i = 0; i < kElectricArcsPerRod; ++i)
    {
        if (!m_LeftElectricArcs[i].Initialize(electricArc, error) || !m_RightElectricArcs[i].Initialize(electricArc, error)) return false;
    }
    ParticleEffectData chargeArc;
    if (!ParticleEffectPresets::Load(kElectricChargeEffect, chargeArc, error)) return false;
    if (!m_LeftChargeArc.Initialize(chargeArc, error) || !m_RightChargeArc.Initialize(chargeArc, error)) return false;
    return true;
}

bool EnemyRobotMelee::InitializeVariant(EnemyRobotData& outData, std::string& error)
{
    if (!EnemyRobotDataLoader::LoadCharacter(EnemyRobotDataLoader::kCharacterPath, outData, error)) return false;

    m_ElectricAttackSettings = outData.ElectricAttack;
    m_AISettings = outData.MeleeAI;
    ParticleEffectData discharge;
    return ParticleEffectPresets::Load("RobotElectricDischarge", discharge, error) && m_DischargeParticles.Initialize(discharge, error);
}

std::optional<EnemyBase::CounterWarning> EnemyRobotMelee::GetCounterWarning() const
{
    const CounterWarningSettings& warning = GetElectricAttackSettings().CounterWarning;
    const std::optional<float> seconds = GetActionController().GetSecondsUntilDischarge();
    if (!IsAlive() || !seconds || *seconds > warning.Seconds) return std::nullopt;
    return CounterWarning{GetBodyCenter(), 1.0f - *seconds / warning.Seconds, warning.Type};
}

void EnemyRobotMelee::UpdateElectricArcs()
{
    const std::vector<Matrix>& bones = GetAnimationController().GetBoneMatrices();
    const Matrix world = GetModelWorld();
    const Matrix leftArmWorld = bones[m_LeftArmBoneIndex] * world;
    const Matrix rightArmWorld = bones[m_RightArmBoneIndex] * world;
    // 画像の横軸を電極に沿わせる。粒子の大きさに FBX の単位変換は掛けない。
    Matrix leftFrame = Matrix::CreateWorld(Vector3::Zero, leftArmWorld.Up(), -leftArmWorld.Backward());
    Matrix rightFrame = Matrix::CreateWorld(Vector3::Zero, -rightArmWorld.Up(), -rightArmWorld.Backward());
    // 区間ごとに上下と前後へ一つずつ置き、隣り合う区間では反対側に置く。
    for (std::size_t i = 0; i < kElectricArcSectionsPerRod; ++i)
    {
        const float fraction = (static_cast<float>(i) + 0.5f) / static_cast<float>(kElectricArcSectionsPerRod);
        const float x = std::lerp(kElectrodeRootX, kElectrodeTipX, fraction);
        const float radiusOffset = (i % 2 == 0) ? -kElectrodeRadius : kElectrodeRadius;
        const float z = kElectrodeCenterZ + radiusOffset;
        leftFrame.Translation(Vector3::Transform(Vector3(-x, 0.0f, z), leftArmWorld));
        rightFrame.Translation(Vector3::Transform(Vector3(x, 0.0f, z), rightArmWorld));
        m_LeftElectricArcs[i].SetAttachmentTransform(leftFrame);
        m_RightElectricArcs[i].SetAttachmentTransform(rightFrame);

        const std::size_t sideArcIndex = i + kElectricArcSectionsPerRod;
        leftFrame.Translation(Vector3::Transform(Vector3(-x, radiusOffset, kElectrodeCenterZ), leftArmWorld));
        rightFrame.Translation(Vector3::Transform(Vector3(x, radiusOffset, kElectrodeCenterZ), rightArmWorld));
        m_LeftElectricArcs[sideArcIndex].SetAttachmentTransform(leftFrame);
        m_RightElectricArcs[sideArcIndex].SetAttachmentTransform(rightFrame);
    }
    // 充電時の大きな火花は電極の中央から発生させる。
    const float centerX = (kElectrodeRootX + kElectrodeTipX) * 0.5f;
    const float topZ = kElectrodeCenterZ - kElectrodeRadius;
    leftFrame.Translation(Vector3::Transform(Vector3(-centerX, 0.0f, topZ), leftArmWorld));
    rightFrame.Translation(Vector3::Transform(Vector3(centerX, 0.0f, topZ), rightArmWorld));
    m_LeftChargeArc.SetAttachmentTransform(leftFrame);
    m_RightChargeArc.SetAttachmentTransform(rightFrame);
}

void EnemyRobotMelee::SetElectricChargeArcsEnabled(bool isEnabled)
{
    m_LeftChargeArc.SetEmissionEnabled(isEnabled);
    m_RightChargeArc.SetEmissionEnabled(isEnabled);
    if (!isEnabled)
    {
        m_LeftChargeArc.ClearParticles();
        m_RightChargeArc.ClearParticles();
    }
}

void EnemyRobotMelee::OnElectricChargeStarted()
{
    m_HasPlayedCounterWarning = false;
    SetElectricChargeArcsEnabled(true);
    m_IsChargeSoundActive = m_ChargeSound.Play("RobotElectricCharge");
}

void EnemyRobotMelee::OnElectricDischarge()
{
    // 蓄力を完走したので、充電音は最後まで鳴らす。
    m_IsChargeSoundActive = false;
    SetElectricChargeArcsEnabled(false);
    if (m_GroundWarning)
    {
        m_GroundWarning->Hide();
    }
    const EnemyRobotElectricAttackSettings& settings = GetElectricAttackSettings();
    const Vector3 groundCenter = GetTransform().GetPosition();
    if (Collider* attack = FindCollider(m_ElectricAttackColliderId))
    {
        attack->sphere = {GetBodyCenter(), settings.Radius};
        attack->Attack = settings.Attack;
        attack->IsEnabled = true;
        m_ElectricAttackRemainingSeconds = settings.ActiveSeconds;
        m_DischargeEvadedTargets.Clear();
        m_HasElectricDischargeHit = false;
    }
    m_DischargeParticles.EmitAt(groundCenter);
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->PlayOneShot("RobotElectricDischarge");
    }
}

void EnemyRobotMelee::OnElectricAttackEnded()
{
    // 蓄力の途中で被弾・死亡・無効化された場合だけ、充電音を止める。
    if (m_IsChargeSoundActive)
    {
        m_ChargeSound.Stop();
        m_IsChargeSoundActive = false;
    }
    SetElectricChargeArcsEnabled(false);
    if (m_GroundWarning)
    {
        m_GroundWarning->Hide();
    }
    // 放電の判定は被弾で打ち切らず、Update の残り時間で閉じる。
}

void EnemyRobotMelee::OnDeath()
{
    for (std::size_t i = 0; i < kElectricArcsPerRod; ++i)
    {
        m_LeftElectricArcs[i].Stop();
        m_RightElectricArcs[i].Stop();
    }
    EnemyRobotBase::OnDeath();
}

void EnemyRobotMelee::IgnoreEvadedAttack(ColliderId attackId, std::uint64_t targetId)
{
    if (attackId == m_ElectricAttackColliderId)
    {
        m_DischargeEvadedTargets.Add(targetId);
    }
}

void EnemyRobotMelee::ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const
{
    for (std::size_t i = 0; i < events.size(); ++i)
    {
        const CollisionEvent& event = events[i];
        if (event.OwnColliderId != m_ElectricAttackColliderId) continue;

        const CharacterBase* target = dynamic_cast<const CharacterBase*>(event.Other);
        const bool isEvaded = m_DischargeEvadedTargets.Contains(event.OtherObjectId);
        if (isEvaded || m_HasElectricDischargeHit || !target || !target->IsAlive() || !IsEnemyOf(*target))
        {
            responses[i].IsAccepted = false;
        }
    }
}

void EnemyRobotMelee::OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider)
{
    if (ownColliderId != m_ElectricAttackColliderId || m_HasElectricDischargeHit || m_DischargeEvadedTargets.Contains(other.GetId())) return;

    const Collider* attack = FindCollider(m_ElectricAttackColliderId);
    if (!attack || !attack->IsEnabled) return;
    CharacterBase* target = FindHitTarget(other, ownCollider, otherCollider);
    if (!target) return;

    // Hurt が複数あっても、一回の放電でプレイヤーに一度だけ当てる。
    m_HasElectricDischargeHit = true;
    const Vector3 direction = otherCollider.GetCenter() - ownCollider.GetCenter();
    target->TakeHit(MakeHitInfo(ownCollider, otherCollider, direction));
}

void EnemyRobotMelee::UpdateAI(float deltaTime)
{
    m_AIController.Update(GetStageCollision(), m_AISettings, deltaTime);
}
