#include "Camera/SpringArm.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "Camera/CameraCollisionQuery.h"

#include "Math/MathUtil.h"

using namespace DirectX::SimpleMath;

namespace
{
    float GetBlend(float speed, float deltaTime)
    {
        // 速度 0 は遅延を無効にする。
        if (speed > 0.0f)
        {
            return 1.0f - std::exp(-speed * deltaTime);
        }
        return 1.0f;
    }
}

// ===== 準備 =====

bool SpringArm::SetSettings(const SpringArmSettings& settings)
{
    if (!std::isfinite(settings.ArmLength) || settings.ArmLength <= 0.0f ||
        !MathUtil::IsFinite(settings.TargetOffset) || !MathUtil::IsFinite(settings.SocketOffset) ||
        !std::isfinite(settings.PositionLagSpeed) || settings.PositionLagSpeed < 0.0f ||
        !std::isfinite(settings.DeadZoneRadius) || settings.DeadZoneRadius < 0.0f ||
        !std::isfinite(settings.FocusCentering) || settings.FocusCentering < 0.0f || settings.FocusCentering > 1.0f ||
        !std::isfinite(settings.CollisionMargin) || settings.CollisionMargin < 0.0f ||
        !std::isfinite(settings.RecoverSpeed) || settings.RecoverSpeed < 0.0f)
    {
        return false;
    }
    m_Settings = settings;
    return true;
}

// ===== 毎フレーム =====

void SpringArm::Update(
    const Vector3& targetPosition,
    float yaw,
    float pitch,
    const ObjectManager& objects,
    const ObjectBase* ignored,
    float deltaTime,
    bool isSnap,
    std::optional<float> armLength,
    bool isCollisionAllowed,
    bool isRotationDirect)
{
    const float desiredLength = armLength.value_or(m_Settings.ArmLength);
    // 無効な間は縮みと回復の状態も持ち越さず、毎フレーム設定どおりの長さにする。
    const bool isCollisionEnabled = isCollisionAllowed && m_Settings.IsCollisionEnabled;
    if (!MathUtil::IsFinite(targetPosition) || !std::isfinite(yaw) || !std::isfinite(pitch) ||
        !std::isfinite(deltaTime) || deltaTime < 0.0f ||
        !std::isfinite(desiredLength) || desiredLength <= 0.0f)
    {
        return;
    }

    const Vector3 desiredPivot = targetPosition + m_Settings.TargetOffset;
    const bool isReset = isSnap || !m_IsInitialized;
    const float positionBlend = GetBlend(m_Settings.PositionLagSpeed, deltaTime);
    const Vector3 previousPivot = m_Pivot;
    m_Pivot = CalculatePivotPosition(targetPosition, deltaTime, isReset);
    const bool isDeadZoneUsed = m_Settings.DeadZoneRadius > 0.0f;
    const Vector3 previousForward = m_Forward;
    m_Forward = {std::sin(yaw) * std::cos(pitch), -std::sin(pitch),
                 std::cos(yaw) * std::cos(pitch)};
    const Vector3 socketOffset = Vector3::TransformNormal(
        m_Settings.SocketOffset,
        Matrix::CreateRotationY(yaw));
    const Vector3 orbitPivot = isDeadZoneUsed ? m_Pivot : desiredPivot;
    m_DesiredPosition = orbitPivot + socketOffset - m_Forward * desiredLength;
    // 支点の移動に二重の遅延を掛けず、旋回と長さの変化だけを補間する。
    if (isDeadZoneUsed && !isReset)
    {
        m_LaggedPosition += m_Pivot - previousPivot;
    }
    // 直線補間で円の内側を切り、旋回中に主役へ寄って見えるのを防ぐ。今フレームの旋回分だけ先に動かす。
    if (isRotationDirect && !isReset)
    {
        const float previousYaw = std::atan2(previousForward.x, previousForward.z);
        const Vector3 previousSocketOffset = Vector3::TransformNormal(
            m_Settings.SocketOffset,
            Matrix::CreateRotationY(previousYaw));
        m_LaggedPosition += (socketOffset - m_Forward * desiredLength) -
            (previousSocketOffset - previousForward * desiredLength);
    }
    m_LaggedPosition = (isReset) ? m_DesiredPosition : Vector3::Lerp(
        m_LaggedPosition,
        m_DesiredPosition,
        positionBlend);

    // 遅れた支点は壁内に入ることがあるため、実際の対象から探査する。
    const Vector3 collisionOrigin = isDeadZoneUsed ? desiredPivot : m_Pivot;
    Vector3 toEnd = m_LaggedPosition - collisionOrigin;
    float length = toEnd.Length();
    float safeLength = length;
    float hitT = 1.0f;
    m_IsColliding = isCollisionEnabled && length > 1.0e-6f &&
        CameraCollisionQuery::RaycastCameraBlock(objects, {collisionOrigin, m_LaggedPosition}, hitT, ignored);
    if (m_IsColliding)
    {
        safeLength = std::max(0.0f, length * hitT - m_Settings.CollisionMargin);
    }

    if (isDeadZoneUsed && !isReset && m_IsColliding)
    {
        // 遮蔽時は支点を対象へ戻し、注視点のずれを抑える。
        const Vector3 pivotDelta = desiredPivot - m_Pivot;
        m_Pivot = desiredPivot;
        m_DesiredPosition += pivotDelta;
        m_LaggedPosition += pivotDelta;
        toEnd = m_LaggedPosition - collisionOrigin;
        length = toEnd.Length();
        safeLength = length;
        hitT = 1.0f;
        m_IsColliding = isCollisionEnabled && length > 1.0e-6f &&
            CameraCollisionQuery::RaycastCameraBlock(objects, {collisionOrigin, m_LaggedPosition}, hitT, ignored);
        if (m_IsColliding)
        {
            safeLength = std::max(0.0f, length * hitT - m_Settings.CollisionMargin);
        }
    }

    // 障害物へ入るときは即座に安全距離まで縮め、離れたときだけ補間する。
    if (!isReset && isCollisionEnabled && m_IsRecovering && safeLength > m_ActualLength)
    {
        m_ActualLength += (safeLength - m_ActualLength) * GetBlend(m_Settings.RecoverSpeed, deltaTime);
        m_ActualLength = std::min(m_ActualLength, safeLength);
        if (safeLength - m_ActualLength < 1.0e-4f)
        {
            m_ActualLength = safeLength;
            m_IsRecovering = m_IsColliding;
        }
    }
    else
    {
        m_ActualLength = safeLength;
        m_IsRecovering = m_IsColliding;
    }
    m_EndPosition = (length > 1.0e-6f) ? collisionOrigin + toEnd * (m_ActualLength / length) : collisionOrigin;
    m_IsInitialized = true;
}

// ===== 細部 =====

void SpringArm::ResetState()
{
    m_IsInitialized = false;
    m_IsColliding = false;
    m_IsRecovering = false;
}

Vector3 SpringArm::CalculatePivotPosition(const Vector3& targetPosition, float deltaTime, bool isSnap) const
{
    if (!MathUtil::IsFinite(targetPosition) || !std::isfinite(deltaTime) || deltaTime < 0.0f) return m_Pivot;

    const Vector3 targetPivot = targetPosition + m_Settings.TargetOffset;
    if (isSnap || !m_IsInitialized) return targetPivot;

    if (m_Settings.DeadZoneRadius <= 0.0f)
    {
        return Vector3::Lerp(m_Pivot, targetPivot, GetBlend(m_Settings.PositionLagSpeed, deltaTime));
    }

    const float distance = Vector3::Distance(targetPivot, m_Pivot);
    if (distance <= 1.0e-6f) return targetPivot;

    // 戻し率 0 は範囲内で静止。時間 0 では pow(0, 0) を使わない。
    float remaining = 1.0f;
    if (deltaTime > 0.0f)
    {
        remaining = std::pow(1.0f - m_Settings.FocusCentering, deltaTime);
    }
    remaining = std::min(remaining, m_Settings.DeadZoneRadius / distance);
    return Vector3::Lerp(targetPivot, m_Pivot, remaining);
}
