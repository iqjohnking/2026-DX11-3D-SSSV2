#include "Object/Character/EnemyRobot/EnemyRobotFlying.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr EnemyRobotTraits kTraits{
        .ModelPath = "assets/model/samgrady_mech_low_poly/converted/enemy_robot_flying.fbx",
        .IsFlying = true,
        .HasAlertSign = true};
}

// ===== 準備 =====

EnemyRobotFlying::EnemyRobotFlying(std::weak_ptr<CharacterBase> target, BulletManager& bullets)
    : EnemyRobotBase(kTraits), m_ActionController(*this), m_Shooting(bullets),
    m_AIController(*this, m_ActionController, GetTargetMemory(), m_Shooting.GetSettings(), m_Shooting.GetPattern(), std::move(target))
{
}

bool EnemyRobotFlying::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    return EnemyRobotBase::PreloadResources(kTraits, cancelled, error);
}

void EnemyRobotFlying::AssignArea(const AreaMovementSettings& settings, std::vector<BoundingBoxAABB> engageBounds, std::optional<float> flyingHeight)
{
    m_HoverHeight = flyingHeight.value_or(m_DefaultHoverHeight);
    EnemyRobotBase::AssignArea(settings, std::move(engageBounds), flyingHeight);
}

// ===== 細部 =====

bool EnemyRobotFlying::InitializeVariant(EnemyRobotData& outData, std::string& error)
{
    EnemyRobotData data;
    EnemyRobotShootingSettings shooting;
    if (!EnemyRobotDataLoader::LoadRangedCharacter(data, shooting, error, true) ||
        !m_Shooting.Initialize(shooting, EnemyRobotDataLoader::kFlyingCharacterPath, error)) return false;

    m_DefaultHoverHeight = data.HoverHeightAboveGround;
    m_HoverHeight = m_DefaultHoverHeight;
    m_HoverReturnSpeed = data.HoverReturnSpeed;
    m_Tilt = data.Tilt;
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

void EnemyRobotFlying::UpdateTilt(float deltaTime)
{
    // 被弾・死亡中は水平へ戻す。
    float target = 0.0f;
    const ActionState state = GetActionState();
    if (IsAlive() && state != ActionState::Damaged)
    {
        if (const std::optional<float> pitch = GetAimPitch())
        {
            target = std::clamp(*pitch, -m_Tilt.MaxAngle, m_Tilt.MaxAngle);
        }
        else if (state == ActionState::Walk || state == ActionState::Run)
        {
            target = -m_Tilt.MoveAngle;
        }
        else if (state == ActionState::WalkBack)
        {
            target = m_Tilt.MoveAngle;
        }
    }
    const float step = m_Tilt.AngleSpeed * deltaTime;
    m_TiltAngle += std::clamp(target - m_TiltAngle, -step, step);
}

Matrix EnemyRobotFlying::GetTiltLocal() const
{
    const Vector3 pivot(0.0f, m_Tilt.PivotHeight, 0.0f);
    return Matrix::CreateTranslation(-pivot) * Matrix::CreateRotationX(m_TiltAngle) * Matrix::CreateTranslation(pivot);
}

void EnemyRobotFlying::TiltHurtCapsule(BoundingCapsule& capsule) const
{
    if (m_TiltAngle == 0.0f) return;

    const Matrix world = GetWorldMatrix();
    Vector3 right = Vector3::TransformNormal(Vector3::Right, world);
    right.Normalize();
    const Vector3 pivot = Vector3::Transform(Vector3(0.0f, m_Tilt.PivotHeight, 0.0f), world);
    const Matrix turn = Matrix::CreateFromAxisAngle(right, m_TiltAngle);
    capsule.StartPoint = pivot + Vector3::TransformNormal(capsule.StartPoint - pivot, turn);
    capsule.EndPoint = pivot + Vector3::TransformNormal(capsule.EndPoint - pivot, turn);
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
