#include "Object/Character/EnemyRobot/EnemyRobotBoss.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 遠距離ロボットの機体を、色と大きさを変えて使う。
}

// ===== 準備 =====

EnemyRobotBoss::EnemyRobotBoss(std::weak_ptr<CharacterBase> target, BulletManager& bullets)
    : EnemyRobotBase(kTraits, std::move(target)), m_Shooting(bullets), m_ElectricAttack(*this), m_ActionController(*this, m_ElectricAttack),
    m_AIController(*this, m_ActionController, GetTargetMemory(), m_Shooting.GetSettings(), m_Shooting.GetPattern())
{
}

bool EnemyRobotBoss::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    EnemyRobotData data;
    EnemyRobotShootingSettings shooting;
    EnemyRobotBossSettings boss;
    if (!EnemyRobotDataLoader::LoadBossCharacter(data, shooting, boss, error)) return false;
    return EnemyRobotBase::PreloadResources(kTraits, data.DeathEffect, cancelled, error) &&
        EnemyRobotElectricAttack::PreloadResources(data.ElectricAttack, cancelled, error);
}

bool EnemyRobotBoss::Initialize(std::string& error)
{
    if (!EnemyRobotBase::Initialize(error)) return false;

    const Vector3& tint = m_BossSettings.Tint;
    GetModelAppearance().Parameters.Tint = {tint.x, tint.y, tint.z, 1.0f};
    return m_ElectricAttack.CreateGroundWarning(error);
}

void EnemyRobotBoss::SetActive(bool isActive)
{
    EnemyRobotBase::SetActive(isActive);
    if (!isActive)
    {
        m_AIController.Reset();
        GetActionController().Interrupt();
        m_ElectricAttack.Reset();
    }
}

// ===== 毎フレーム =====

void EnemyRobotBoss::Update(float deltaTime)
{
    m_ElectricAttack.BeginFrame(deltaTime);
    EnemyRobotBase::Update(deltaTime);
    m_ElectricAttack.UpdatePresentation();
}

// ===== 細部 =====

bool EnemyRobotBoss::InitializeVariant(EnemyRobotData& outData, std::string& error)
{
    EnemyRobotData data;
    EnemyRobotShootingSettings shooting;
    EnemyRobotBossSettings boss;
    if (!EnemyRobotDataLoader::LoadBossCharacter(data, shooting, boss, error) ||
        !m_Shooting.Initialize(shooting, EnemyRobotDataLoader::kBossCharacterPath, error) ||
        !m_ElectricAttack.Initialize(data.ElectricAttack, error)) return false;

    m_BossSettings = boss;
    outData = std::move(data);
    return true;
}

void EnemyRobotBoss::UpdateAI(float deltaTime)
{
    m_AIController.Update(deltaTime);
    UpdateAim(deltaTime);
    if (m_AIController.ConsumeTimedShot())
    {
        FireWave();
    }
}

void EnemyRobotBoss::OnShootEvent()
{
    if (m_Shooting.GetPattern().IntervalMaxSeconds <= 0.0f)
    {
        FireWave();
    }
}

void EnemyRobotBoss::FireWave()
{
    // 両腕の弾を機体の正面の一点へ集める。左右の狙いは機体の旋回だけで決まる。
    Vector3 forward = Vector3::TransformNormal(Vector3::Forward, GetWorldMatrix());
    forward.y = 0.0f;
    forward.Normalize();
    Vector3 aimPoint = GetMuzzlePosition(0.0f) + forward * m_AimDistance;
    aimPoint.y += std::tan(m_AimPitch) * m_AimDistance;
    const std::array<Vector3, 2> muzzles{GetMuzzlePosition(1.0f), GetMuzzlePosition(-1.0f)};
    const std::shared_ptr<CharacterBase> target = GetTarget();
    m_Shooting.FireWaveToward(*this, muzzles, target.get(), aimPoint);
    m_AIController.OnWaveFired();
}

void EnemyRobotBoss::UpdateAim(float deltaTime)
{
    const std::shared_ptr<CharacterBase> target = GetTarget();
    if (!target || m_AIController.IsDirectionLocked()) return;

    // 銃口は人の背より高いので、足元ではなく体の中央を狙う。
    const BoundingCapsule& capsule = target->GetMovement().GetCapsule();
    const Vector3 offset = (capsule.StartPoint + capsule.EndPoint) * 0.5f - GetMuzzlePosition(0.0f);
    // 懐に入られても左右の弾が目の前で交差しないよう、放電の距離より手前には集めない。
    m_AimDistance = std::max(std::hypot(offset.x, offset.z), GetElectricAttackSettings().TriggerRange);
    const float targetPitch = std::atan2(offset.y, m_AimDistance);
    // 撃つ前は標的へ合わせておき、撃ち始めたら跳ばれてもすぐには追わない。
    const float maxStep = m_AIController.IsShooting() ? GetActionSettings().Shoot.TurnSpeed * deltaTime : DirectX::XM_PI;
    m_AimPitch += std::clamp(targetPitch - m_AimPitch, -maxStep, maxStep);
}

Vector3 EnemyRobotBoss::GetMuzzlePosition(float side) const
{
    // 王は傾かないので、銃口は機体の姿勢だけで決まる。銃口の位置は設定で大きさに合わせてある。
    Vector3 offset = m_Shooting.GetSettings().MuzzleOffset;
    offset.x *= side;
    return Vector3::Transform(offset, GetWorldMatrix());
}

void EnemyRobotBoss::ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const
{
    m_ElectricAttack.ResolveCollisions(events, responses);
}

void EnemyRobotBoss::OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider)
{
    m_ElectricAttack.OnCollision(other, ownColliderId, ownCollider, otherCollider, FindHitTarget(other, ownCollider, otherCollider));
}
