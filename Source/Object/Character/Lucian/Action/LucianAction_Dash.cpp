#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>

#include "Object/Character/Lucian/LucianCharacter.h"

using ActionState = LucianActionController::ActionState;
using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

namespace
{
    // V1 の加速・減速曲線。区間の中点で速度を評価する。
    float DashSpeedAt(float seconds, const LucianActionSettings& settings, float duration)
    {
        const float time = std::clamp(seconds, 0.0f, duration);
        float t = 1.0f;
        if (settings.AccelerationSeconds > 0.0f && time < settings.AccelerationSeconds)
        {
            t = time / settings.AccelerationSeconds;
        }
        else if (settings.DecelerationSeconds > 0.0f && time > duration - settings.DecelerationSeconds)
        {
            t = (duration - time) / settings.DecelerationSeconds;
        }
        return settings.MaxSpeed * t * t * (3.0f - 2.0f * t);
    }
}

bool LucianActionController::BeginDashForward(const Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::DashForward)) return false;
    // Run 接続資格は要求した時点の Walk 状態で決め、前の判定を閉じる前に保存する。
    m_CanDashStartRun = !m_IsWalkRequested;
    InitializeActionState(ActionState::DashForward);
    ResetActionTiming();
    EnterDash(direction);
    BeginActionEvents(true);
    return true;
}

bool LucianActionController::BeginDashBackward(const Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::DashBackward)) return false;
    InitializeActionState(ActionState::DashBackward);
    m_CanDashStartRun = false;
    ResetActionTiming();
    EnterDash(direction);
    BeginActionEvents(true);
    return true;
}

// ===== 閃避: 開始方向と時間曲線 =====
void LucianActionController::EnterDash(const Vector3& horizontal)
{
    if (m_State == ActionState::DashForward)
    {
        m_DashDirection = horizontal;
        Vector3 rotation = m_Character.GetTransform().GetRotation();
        rotation.y = std::atan2(-horizontal.x, -horizontal.z);
        m_Character.GetTransform().SetRotation(rotation);
    }
    else
    {
        m_DashDirection = Vector3::TransformNormal(Vector3::Backward, Matrix::CreateRotationY(m_ActionStartYaw));
    }
}

Vector3 LucianActionController::UpdateDashVelocity(float deltaTime)
{
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(m_State);
    if (!settings)
    {
        FinishAction();
        return Vector3::Zero;
    }
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase) return Vector3::Zero;
    const float duration = phase->DurationSeconds;
    const float start = std::clamp(m_PreviousPhaseSeconds, 0.0f, duration);
    const float end = std::clamp(m_PhaseElapsedSeconds, 0.0f, duration);
    // 終了をまたぐフレームは、残りの有効時間を含めた平均速度にする。
    const float activeTimeRatio = (deltaTime > 0.0f) ? (end - start) / deltaTime : 0.0f;
    return m_DashDirection * DashSpeedAt((start + end) * 0.5f, *settings, duration) * activeTimeRatio;
}

bool LucianActionController::CanContinueDashAsRun(const Input& input) const
{
    // 空中で終わった前方ダッシュも従来どおり接続する。入力無効時は方向が 0 になる。
    if (m_State != ActionState::DashForward) return false;
    if (!m_CanDashStartRun) return false;
    if (!IsDirectionPresent(input.Direction)) return false;
    if (input.IsWalkRequested) return false;
    return true;
}

void LucianActionController::UpdateDashCompletion(const Input& input)
{
    if (GetActionElapsedSeconds() < GetActionDurationSeconds()) return;
    if (CanContinueDashAsRun(input))
    {
        m_IsRunning = true;
        m_PreviousRunDirection = m_DashDirection;
        m_RunDirectionMemorySeconds = m_Character.m_ActionSettings.Run.DirectionMemorySeconds;
    }
    FinishAction();
}
