#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"

#include <cmath>
#include <utility>
#include <vector>

#include "Graphics/Animation/Skeleton.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr EnemyRobotTraits kTraits{
        .ModelPath = "assets/model/samgrady_mech_low_poly/converted/enemy_robot_melee_electric.fbx",
        .HasElectricDischarge = true,
        .IsMelee = true,
        .HasAlertSign = true};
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
    : EnemyRobotBase(kTraits), m_ElectricAttack(*this), m_ActionController(*this, m_ElectricAttack),
    m_AIController(*this, GetActionController(), GetTargetMemory(), std::move(target))
{
}

// ===== 準備 =====

bool EnemyRobotMelee::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    if (!EnemyRobotBase::PreloadResources(kTraits, cancelled, error)) return false;
    if (!ParticleEffectLoader::Preload(kElectricArcEffect, cancelled, error)) return false;
    if (!ParticleEffectLoader::Preload(kElectricChargeEffect, cancelled, error)) return false;
    return EnemyRobotElectricAttack::PreloadResources(cancelled, error);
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
    return m_ElectricAttack.CreateGroundWarning(error);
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
        m_ElectricAttack.Reset();
    }
}

// ===== 毎フレーム =====

bool EnemyRobotMelee::IsEngaging() const
{
    const ActionState state = GetActionState();
    if (state == ActionState::ElectricAttack) return true;

    return state != ActionState::Damaged && state != ActionState::Dead && m_AIController.IsEngaging();
}

void EnemyRobotMelee::Update(float deltaTime)
{
    m_ElectricAttack.BeginFrame(deltaTime);
    EnemyRobotBase::Update(deltaTime);
    if (std::isfinite(deltaTime) && deltaTime >= 0.0f && IsAlive())
    {
        UpdateElectricArcs();
    }
    m_ElectricAttack.UpdatePresentation();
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
    if (!ParticleEffectLoader::Load(kElectricArcEffect, electricArc, error)) return false;
    for (std::size_t i = 0; i < kElectricArcsPerRod; ++i)
    {
        if (!m_LeftElectricArcs[i].Initialize(electricArc, error) || !m_RightElectricArcs[i].Initialize(electricArc, error)) return false;
    }
    ParticleEffectData chargeArc;
    if (!ParticleEffectLoader::Load(kElectricChargeEffect, chargeArc, error)) return false;
    if (!m_LeftChargeArc.Initialize(chargeArc, error) || !m_RightChargeArc.Initialize(chargeArc, error)) return false;
    return true;
}

bool EnemyRobotMelee::InitializeVariant(EnemyRobotData& outData, std::string& error)
{
    if (!EnemyRobotDataLoader::LoadCharacter(EnemyRobotDataLoader::kCharacterPath, outData, error)) return false;

    m_AISettings = outData.MeleeAI;
    return m_ElectricAttack.Initialize(outData.ElectricAttack, error);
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

void EnemyRobotMelee::OnDeath()
{
    for (std::size_t i = 0; i < kElectricArcsPerRod; ++i)
    {
        m_LeftElectricArcs[i].Stop();
        m_RightElectricArcs[i].Stop();
    }
    EnemyRobotBase::OnDeath();
}

void EnemyRobotMelee::ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const
{
    m_ElectricAttack.ResolveCollisions(events, responses);
}

void EnemyRobotMelee::OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider)
{
    m_ElectricAttack.OnCollision(other, ownColliderId, ownCollider, otherCollider, FindHitTarget(other, ownCollider, otherCollider));
}

void EnemyRobotMelee::UpdateAI(float deltaTime)
{
    m_AIController.Update(GetStageCollision(), m_AISettings, deltaTime);
}
