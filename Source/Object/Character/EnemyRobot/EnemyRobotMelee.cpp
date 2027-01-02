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
    // 電極の露出部。FBX のスキニング前の座標で指定する。
    constexpr float kElectrodeRootX = 19.0f;
    constexpr float kElectrodeTipX = 53.937f;
    constexpr float kElectrodeCenterZ = -85.0394f;
    constexpr float kElectrodeRadius = 2.95f;

    bool InitializeRodEffects(const std::string& name, ParticleEffect& left, ParticleEffect& right, std::string& error)
    {
        ParticleEffectData data;
        if (!ParticleEffectLoader::Load(name, data, error)) return false;
        if (!data.IsLooping)
        {
            error = name + " requires a looping particle effect.";
            return false;
        }
        return left.Initialize(data, error) && right.Initialize(data, error);
    }
}

// ===== 初期化 =====

EnemyRobotMelee::EnemyRobotMelee(std::weak_ptr<CharacterBase> target)
    : EnemyRobotBase(kTraits, std::move(target)), m_ElectricAttack(*this), m_JumpKick(*this),
    m_ActionController(*this, m_ElectricAttack, m_JumpKick), m_AIController(*this, GetActionController(), GetTargetMemory())
{
}

// ===== 準備 =====

bool EnemyRobotMelee::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    EnemyRobotData data;
    if (!EnemyRobotDataLoader::LoadCharacter(EnemyRobotDataLoader::kCharacterPath, data, error)) return false;
    if (!EnemyRobotBase::PreloadResources(kTraits, data.DeathEffect, cancelled, error)) return false;
    if (!ParticleEffectLoader::Preload(data.RodArcEffect, cancelled, error)) return false;
    if (!ParticleEffectLoader::Preload(data.RodChargeEffect, cancelled, error)) return false;
    return EnemyRobotElectricAttack::PreloadResources(data.ElectricAttack, cancelled, error);
}

bool EnemyRobotMelee::Initialize(std::string& error)
{
    if (!EnemyRobotBase::Initialize(error)) return false;

    UpdateElectricArcs();
    m_LeftElectricArc.SetEmissionEnabled(true);
    m_RightElectricArc.SetEmissionEnabled(true);
    return m_ElectricAttack.CreateGroundWarning(error);
}

void EnemyRobotMelee::SetActive(bool isActive)
{
    EnemyRobotBase::SetActive(isActive);
    const bool canEmit = isActive && IsAlive();
    if (canEmit && m_LeftElectricArc.IsInitialized())
    {
        UpdateElectricArcs();
    }
    m_LeftElectricArc.SetEmissionEnabled(canEmit);
    m_RightElectricArc.SetEmissionEnabled(canEmit);
    if (!isActive)
    {
        m_LeftElectricArc.ClearParticles();
        m_RightElectricArc.ClearParticles();
        m_AIController.Reset();
        GetActionController().CancelElectricAttack();
        GetActionController().CancelJumpKick();
        m_ElectricAttack.Reset();
    }
}

// ===== 毎フレーム =====

bool EnemyRobotMelee::IsEngaging() const
{
    const ActionState state = GetActionState();
    if (state == ActionState::ElectricAttack || state == ActionState::JumpKick) return true;

    return state != ActionState::Damaged && state != ActionState::Vulnerable && state != ActionState::Dead && m_AIController.IsEngaging();
}

void EnemyRobotMelee::Update(float deltaTime)
{
    m_ElectricAttack.BeginFrame(deltaTime);
    m_JumpKick.BeginFrame();
    EnemyRobotBase::Update(deltaTime);
    if (std::isfinite(deltaTime) && deltaTime >= 0.0f && IsAlive())
    {
        UpdateElectricArcs();
    }
    m_ElectricAttack.UpdatePresentation();
    m_JumpKick.UpdatePresentation();
}

std::optional<EnemyBase::CounterWarning> EnemyRobotMelee::GetCounterWarning() const
{
    const std::optional<CounterWarning> electric = m_ElectricAttack.GetCounterWarning();
    return electric ? electric : m_JumpKick.GetCounterWarning();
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
    return true;
}

bool EnemyRobotMelee::InitializeVariant(EnemyRobotData& outData, std::string& error)
{
    if (!EnemyRobotDataLoader::LoadCharacter(EnemyRobotDataLoader::kCharacterPath, outData, error)) return false;

    m_AISettings = outData.MeleeAI;
    m_JumpKick.Initialize(outData.JumpKick);
    if (!m_ElectricAttack.Initialize(outData.ElectricAttack, error)) return false;
    if (!InitializeRodEffects(outData.RodArcEffect, m_LeftElectricArc, m_RightElectricArc, error)) return false;
    return InitializeRodEffects(outData.RodChargeEffect, m_LeftChargeArc, m_RightChargeArc, error);
}

void EnemyRobotMelee::UpdateElectricArcs()
{
    const std::vector<Matrix>& bones = GetAnimationController().GetBoneMatrices();
    const Matrix world = GetModelWorld();
    const Matrix leftArmWorld = bones[m_LeftArmBoneIndex] * world;
    const Matrix rightArmWorld = bones[m_RightArmBoneIndex] * world;
    // 局所 +X は電極の根元から先端へ。粒子の大きさに FBX の単位変換は掛けない。
    const Vector3 leftRoot = Vector3::Transform(Vector3(-kElectrodeRootX, 0.0f, kElectrodeCenterZ), leftArmWorld);
    const Vector3 rightRoot = Vector3::Transform(Vector3(kElectrodeRootX, 0.0f, kElectrodeCenterZ), rightArmWorld);
    Matrix leftFrame = Matrix::CreateWorld(leftRoot, leftArmWorld.Up(), -leftArmWorld.Backward());
    Matrix rightFrame = Matrix::CreateWorld(rightRoot, -rightArmWorld.Up(), -rightArmWorld.Backward());
    // 通常の電弧は根元を基準にし、発生範囲は各発射元の Shape で決める。
    m_LeftElectricArc.SetAttachmentTransform(leftFrame);
    m_RightElectricArc.SetAttachmentTransform(rightFrame);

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
    m_LeftElectricArc.Stop();
    m_RightElectricArc.Stop();
    EnemyRobotBase::OnDeath();
}

void EnemyRobotMelee::ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const
{
    m_ElectricAttack.ResolveCollisions(events, responses);
    m_JumpKick.ResolveCollisions(events, responses);
}

void EnemyRobotMelee::OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider)
{
    CharacterBase* target = FindHitTarget(other, ownCollider, otherCollider);
    m_ElectricAttack.OnCollision(other, ownColliderId, ownCollider, otherCollider, target);
    m_JumpKick.OnCollision(ownColliderId, ownCollider, otherCollider, target);
}

void EnemyRobotMelee::UpdateAI(float deltaTime)
{
    m_AIController.Update(GetStageCollision(), m_AISettings, deltaTime);
}
