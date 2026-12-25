#include "Object/Character/EnemyRobot/EnemyRobotRanged.h"

#include <utility>

#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr EnemyRobotTraits kTraits{
        .ModelPath = "assets/model/samgrady_mech_low_poly/converted/enemy_robot_ranged.fbx",
        .HasAlertSign = true};
}

// ===== 準備 =====

EnemyRobotRanged::EnemyRobotRanged(std::weak_ptr<CharacterBase> target, BulletManager& bullets)
    : EnemyRobotBase(kTraits), m_ActionController(*this), m_Shooting(bullets),
    m_AIController(*this, m_ActionController, GetTargetMemory(), m_Shooting.GetSettings(), m_Shooting.GetPattern(), std::move(target))
{
}

bool EnemyRobotRanged::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    return EnemyRobotBase::PreloadResources(kTraits, cancelled, error);
}

// ===== 細部 =====

bool EnemyRobotRanged::InitializeVariant(EnemyRobotData& outData, std::string& error)
{
    EnemyRobotData data;
    EnemyRobotShootingSettings shooting;
    if (!EnemyRobotDataLoader::LoadRangedCharacter(data, shooting, error) ||
        !m_Shooting.Initialize(shooting, EnemyRobotDataLoader::kRangedCharacterPath, error)) return false;

    outData = std::move(data);
    return true;
}

void EnemyRobotRanged::UpdateAI(float deltaTime)
{
    m_AIController.Update(deltaTime);
    if (m_AIController.ConsumeTimedShot())
    {
        FireWave();
    }
}

void EnemyRobotRanged::OnShootEvent()
{
    if (m_Shooting.GetPattern().IntervalMaxSeconds <= 0.0f)
    {
        FireWave();
    }
}

void EnemyRobotRanged::FireWave()
{
    // 地上型は傾かないので、銃口は機体の姿勢だけで決まる。
    const Vector3 muzzle = Vector3::Transform(m_Shooting.GetSettings().MuzzleOffset, GetWorldMatrix());
    const std::shared_ptr<CharacterBase> target = m_AIController.GetTarget();
    if (m_Shooting.FireWave(*this, muzzle, target.get(), std::nullopt))
    {
        m_AIController.OnWaveFired();
    }
}
