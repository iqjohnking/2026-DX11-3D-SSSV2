#include "LucianActionController.h"

#include <algorithm>
#include <cmath>
#include "LucianCharacter.h"

using State = LucianActionController::State;
using Animation = LucianAnimationState;
using Mode = LucianCharacter::Mode;
using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

namespace
{
    // V1 の加速・減速曲線。区間の中点で速度を評価する。
    float DashSpeedAt(float seconds, const LucianActionSettings& settings)
    {
        const float time = std::clamp(seconds, 0.0f, settings.DurationSeconds);
        float t = 1.0f;
        if (settings.AccelerationSeconds > 0.0f && time < settings.AccelerationSeconds)
            t = time / settings.AccelerationSeconds;
        else if (settings.DecelerationSeconds > 0.0f && time > settings.DurationSeconds - settings.DecelerationSeconds)
            t = (settings.DurationSeconds - time) / settings.DecelerationSeconds;
        return settings.MaxSpeed * t * t * (3.0f - 2.0f * t);
    }

}

// ===== 閃避: 開始方向と時間曲線 =====
void LucianActionController::EnterDash(const Vector3& horizontal)
{
    if (m_State == State::DashForward)
    {
        m_DashDirection = horizontal;
        Vector3 rotation = m_Character.GetTransform().GetRotation();
        rotation.y = std::atan2(-horizontal.x, -horizontal.z);
        m_Character.GetTransform().SetRotation(rotation);
    }
    else
        m_DashDirection = Vector3::TransformNormal(Vector3::Backward, Matrix::CreateRotationY(m_ActionStartYaw));
}

Vector3 LucianActionController::UpdateDashVelocity(float deltaTime)
{
    const LucianActionSettings* found = m_Character.m_ActionSettings.Find(m_State);
    if (!found)
    {
        FinishAction();
        return Vector3::Zero;
    }
    const LucianActionSettings& settings = *found;
    const float start = std::clamp(m_ActionElapsedSeconds, 0.0f, settings.DurationSeconds);
    const float end = std::clamp(m_ActionElapsedSeconds + deltaTime, 0.0f, settings.DurationSeconds);
    // 終了をまたぐフレームは、残りの有効時間を含めた平均速度にする。
    const float activeTimeRatio = (deltaTime > 0.0f) ? (end - start) / deltaTime : 0.0f;
    const Vector3 velocity = m_DashDirection * DashSpeedAt((start + end) * 0.5f, settings) * activeTimeRatio;
    m_ActionElapsedSeconds += deltaTime;
    return velocity;
}

void LucianActionController::UpdateDashCompletion(const Input& input)
{
    if (GetActionElapsedSeconds() < GetActionDurationSeconds()) return;
    if (m_State == State::DashForward && m_DashCanStartRun && input.Direction.LengthSquared() > 1.0e-6f && !input.Walk)
    {
        m_IsRunning = true;
        m_PreviousRunDirection = m_DashDirection;
        m_RunDirectionMemorySeconds = m_Character.m_ActionSettings.Run.DirectionMemorySeconds;
    }
    FinishAction();
}
