#include "Object/Character/EnemyRobot/EnemyRobotBoss.h"

#include <utility>

#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

EnemyRobotBoss::EnemyRobotBoss(std::weak_ptr<CharacterBase> target, BulletManager& bullets)
    : EnemyRobotBase(Variant::Boss), m_ActionController(*this), m_Shooting(bullets), m_ElectricAttack(*this),
    m_AIController(*this, m_ActionController, m_Shooting.GetSettings(), m_Shooting.GetPattern(), std::move(target))
{
}

bool EnemyRobotBoss::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    return EnemyRobotBase::PreloadResources(Variant::Boss, cancelled, error) &&
        EnemyRobotElectricAttack::PreloadResources(cancelled, error);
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
    // 王は傾かないので、銃口は機体の姿勢だけで決まる。銃口の位置は設定で大きさに合わせてある。
    const Vector3 muzzle = Vector3::Transform(m_Shooting.GetSettings().MuzzleOffset, GetWorldMatrix());
    const std::shared_ptr<CharacterBase> target = m_AIController.GetTarget();
    if (m_Shooting.FireWave(*this, muzzle, target.get(), std::nullopt))
    {
        m_AIController.OnWaveFired();
    }
}

void EnemyRobotBoss::ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const
{
    m_ElectricAttack.ResolveCollisions(events, responses);
}

void EnemyRobotBoss::OnCollision(ObjectBase& other, ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider)
{
    m_ElectricAttack.OnCollision(other, ownColliderId, ownCollider, otherCollider, FindHitTarget(other, ownCollider, otherCollider));
}
