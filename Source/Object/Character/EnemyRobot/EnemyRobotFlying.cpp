#include "Object/Character/EnemyRobot/EnemyRobotFlying.h"

#include <cmath>
#include <utility>

#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

EnemyRobotFlying::EnemyRobotFlying(std::weak_ptr<CharacterBase> target, BulletManager& bullets)
    : EnemyRobotBase(Variant::Flying), m_ActionController(*this), m_Shooting(bullets),
    m_AIController(*this, m_ActionController, m_Shooting.GetSettings(), m_Shooting.GetPattern(), std::move(target))
{
}

// ===== 細部 =====

bool EnemyRobotFlying::InitializeVariant(EnemyRobotData& outData, std::string& error)
{
    EnemyRobotData data;
    EnemyRobotShootingSettings shooting;
    if (!EnemyRobotDataLoader::LoadRangedCharacter(data, shooting, error, true) ||
        !m_Shooting.Initialize(shooting, EnemyRobotDataLoader::kFlyingCharacterPath, error)) return false;

    m_HoverReturnSpeed = data.HoverReturnSpeed;
    m_FlightEaseRate = data.FlightEaseRate;
    outData = std::move(data);
    return true;
}

void EnemyRobotFlying::UpdateAI(float deltaTime)
{
    m_AIController.Update(deltaTime);
    if (m_AIController.ConsumeTimedShot())
    {
        FireWave();
    }
}

void EnemyRobotFlying::OnShootEvent()
{
    if (m_Shooting.GetPattern().IntervalMaxSeconds <= 0.0f)
    {
        FireWave();
    }
}

std::optional<float> EnemyRobotFlying::GetAimPitch() const
{
    if (!m_AIController.IsShooting()) return std::nullopt;

    const std::optional<Vector3> target = m_AIController.FindTargetPosition();
    if (!target) return std::nullopt;

    // 銃口の高さから標的を見る角度。
    const Vector3 offset = *target - GetWorldPosition() - Vector3(0.0f, m_Shooting.GetSettings().MuzzleOffset.y, 0.0f);
    return std::atan2(offset.y, std::hypot(offset.x, offset.z));
}

void EnemyRobotFlying::FireWave()
{
    // 向き固定の波は、一波目の仰角を保つ。それ以外は標的の高さへ合わせ直す。
    std::optional<Vector3> aimTarget;
    if (!m_AIController.IsDirectionLocked())
    {
        aimTarget = m_AIController.FindTargetPosition();
        if (!aimTarget) return;
    }
    // 一波ごとに左右の腕を交互に使う。銃口は機体の傾きに追従する。
    Vector3 muzzleOffset = m_Shooting.GetSettings().MuzzleOffset;
    muzzleOffset.x = m_IsOtherArm ? -muzzleOffset.x : muzzleOffset.x;
    const Vector3 muzzle = Vector3::Transform(muzzleOffset, GetTiltLocal() * GetWorldMatrix());
    const std::shared_ptr<CharacterBase> target = m_AIController.GetTarget();
    if (!m_Shooting.FireWave(*this, muzzle, target.get(), aimTarget)) return;

    m_IsOtherArm = !m_IsOtherArm;
    m_AIController.OnWaveFired();
}
