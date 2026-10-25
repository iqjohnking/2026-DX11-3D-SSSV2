#include "CameraArm.h"

#include <algorithm>
#include <cmath>
#include "CollisionSystem.h"

using namespace DirectX::SimpleMath;

namespace
{
    bool IsFinite(const Vector3& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    }

    float GetBlend(float speed, float deltaTime)
    {
        // 速度 0 は遅延を無効にする。
        return (speed > 0.0f) ? 1.0f - std::exp(-speed * deltaTime) : 1.0f;
    }
}

bool CameraArm::SetSettings(const CameraArmSettings& settings)
{
    if (!std::isfinite(settings.ArmLength) || settings.ArmLength <= 0.0f ||
        !IsFinite(settings.TargetOffset) || !IsFinite(settings.SocketOffset) ||
        !std::isfinite(settings.PositionLagSpeed) || settings.PositionLagSpeed < 0.0f ||
        !std::isfinite(settings.CollisionMargin) || settings.CollisionMargin < 0.0f ||
        !std::isfinite(settings.RecoverSpeed) || settings.RecoverSpeed < 0.0f)
        return false;
    m_Settings = settings;
    return true;
}

void CameraArm::ResetState()
{
    m_Initialized = false;
    m_HasCollision = false;
    m_Recovering = false;
}

void CameraArm::Update(
    const Vector3& targetPosition,
    float yaw,
    float pitch,
    const CollisionSystem& collision,
    float deltaTime,
    bool snap,
    std::optional<float> armLength)
{
    const float desiredLength = armLength.value_or(m_Settings.ArmLength);
    if (!IsFinite(targetPosition) || !std::isfinite(yaw) || !std::isfinite(pitch) ||
        !std::isfinite(deltaTime) || deltaTime < 0.0f ||
        !std::isfinite(desiredLength) || desiredLength <= 0.0f)
        return;

    const Vector3 desiredPivot = targetPosition + m_Settings.TargetOffset;
    const bool reset = snap || !m_Initialized;
    const float positionBlend = GetBlend(m_Settings.PositionLagSpeed, deltaTime);
    // 支点と臂端を同じ割合で追従させ、対象の移動で視線を傾けない。
    m_Pivot = (reset) ? desiredPivot : Vector3::Lerp(m_Pivot, desiredPivot, positionBlend);
    m_Forward = {std::sin(yaw) * std::cos(pitch), -std::sin(pitch),
                 std::cos(yaw) * std::cos(pitch)};
    const Vector3 socketOffset = Vector3::TransformNormal(
        m_Settings.SocketOffset,
        Matrix::CreateRotationY(yaw));
    m_DesiredPosition = desiredPivot + socketOffset - m_Forward * desiredLength;
    m_LaggedPosition = (reset) ? m_DesiredPosition : Vector3::Lerp(
        m_LaggedPosition,
        m_DesiredPosition,
        positionBlend);

    const Vector3 toEnd = m_LaggedPosition - m_Pivot;
    const float length = toEnd.Length();
    float safeLength = length;
    float hitT = 1.0f;
    m_HasCollision = m_Settings.CollisionEnabled && length > 1.0e-6f &&
        collision.RaycastStage({m_Pivot, m_LaggedPosition}, hitT);
    if (m_HasCollision)
        safeLength = std::max(0.0f, length * hitT - m_Settings.CollisionMargin);

    // 障害物へ入るときは即座に安全距離まで縮め、離れたときだけ補間する。
    if (!reset && m_Settings.CollisionEnabled && m_Recovering && safeLength > m_ActualLength)
    {
        m_ActualLength += (safeLength - m_ActualLength) * GetBlend(m_Settings.RecoverSpeed, deltaTime);
        m_ActualLength = std::min(m_ActualLength, safeLength);
        if (safeLength - m_ActualLength < 1.0e-4f)
        {
            m_ActualLength = safeLength;
            m_Recovering = m_HasCollision;
        }
    }
    else
    {
        m_ActualLength = safeLength;
        m_Recovering = m_HasCollision;
    }
    m_EndPosition = (length > 1.0e-6f) ? m_Pivot + toEnd * (m_ActualLength / length) : m_Pivot;
    m_Initialized = true;
}
