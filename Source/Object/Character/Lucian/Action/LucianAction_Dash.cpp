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
    float GetDashSpeedAt(float elapsedSeconds, const LucianActionSettings& dashSettings, float durationSeconds)
    {
        const float clampedSeconds = std::clamp(elapsedSeconds, 0.0f, durationSeconds);
        float rampRatio = 1.0f;
        if (dashSettings.AccelerationSeconds > 0.0f && clampedSeconds < dashSettings.AccelerationSeconds)
        {
            rampRatio = clampedSeconds / dashSettings.AccelerationSeconds;
        }
        else if (dashSettings.DecelerationSeconds > 0.0f && clampedSeconds > durationSeconds - dashSettings.DecelerationSeconds)
        {
            rampRatio = (durationSeconds - clampedSeconds) / dashSettings.DecelerationSeconds;
        }
        return dashSettings.MaxSpeed * rampRatio * rampRatio * (3.0f - 2.0f * rampRatio);
    }
}

bool LucianActionController::BeginDashForward(const Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::DashForward)) return false;

    // Run 接続資格は要求した時点の Walk 状態で決め、前の判定を閉じる前に保存する。
    m_CanContinueDashAsRun = !m_IsWalkRequested;
    InitializeActionState(ActionState::DashForward);
    ResetForActionStart();
    EnterDash(direction);
    BeginActionEvents(true);
    return true;
}

bool LucianActionController::BeginDashBackward(const Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::DashBackward)) return false;

    InitializeActionState(ActionState::DashBackward);
    m_CanContinueDashAsRun = false;
    ResetForActionStart();
    EnterDash(direction);
    BeginActionEvents(true);
    return true;
}

// ===== 回避: 開始方向と時間曲線 =====
void LucianActionController::EnterDash(const Vector3& direction)
{
    if (m_ActionState == ActionState::DashForward)
    {
        m_DashDirection = direction;
        Vector3 rotation = m_Character.GetTransform().GetRotation();
        rotation.y = std::atan2(-direction.x, -direction.z);
        m_Character.GetTransform().SetRotation(rotation);
    }
    else
    {
        m_DashDirection = Vector3::TransformNormal(Vector3::Backward, Matrix::CreateRotationY(m_ActionStartYaw));
    }
}

Vector3 LucianActionController::UpdateDashVelocity(float deltaTime)
{
    const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(m_ActionState);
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
    return m_DashDirection * GetDashSpeedAt((start + end) * 0.5f, *settings, duration) * activeTimeRatio;
}

bool LucianActionController::CanContinueDashAsRun(const Input& input) const
{
    // 空中で終わった前方ダッシュも従来どおり接続する。入力無効時は方向が 0 になる。
    if (m_ActionState != ActionState::DashForward) return false;

    if (!m_CanContinueDashAsRun) return false;

    if (!HasDirection(input.Direction)) return false;

    if (input.IsWalkRequested) return false;

    return true;
}

void LucianActionController::UpdateDash(const Input& input)
{
    if (GetCurrentPhaseElapsedSeconds() < GetCurrentPhaseDurationSeconds()) return;

    if (CanContinueDashAsRun(input))
    {
        m_HasRunIntent = true;
        m_PreviousRunDirection = m_DashDirection;
        m_RunDirectionMemorySeconds = m_Character.m_ActionSettings.Run.DirectionMemorySeconds;
    }
    FinishAction();
}
