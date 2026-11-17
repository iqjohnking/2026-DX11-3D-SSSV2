#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>

#include "Object/Character/Lucian/LucianCharacter.h"

using ActionState = LucianActionController::ActionState;
using Vector3 = DirectX::SimpleMath::Vector3;

// 開始：表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginSpinAttack(const DirectX::SimpleMath::Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::SpinAttack)) return false;

    InitializeActionState(ActionState::SpinAttack);
    m_CanContinueDashAsRun = false;
    m_HasRunIntent = false;
    ResetForActionStart();
    EnterSwordAttack(direction);
    BeginActionEvents(true);
    return true;
}

// 開始時に決めた方向へ、回転とは独立に一定の速さで進む。
Vector3 LucianActionController::UpdateSpinAttackRotationAndVelocity()
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (phase && phase->DurationSeconds > 0.0f && m_PhaseElapsedSeconds < phase->DurationSeconds)
    {
        const float previousRatio = std::clamp(m_PreviousPhaseSeconds / phase->DurationSeconds, 0.0f, 1.0f);
        const float currentRatio = std::clamp(m_PhaseElapsedSeconds / phase->DurationSeconds, 0.0f, 1.0f);
        const float previousCompletedTurns = std::floor(previousRatio * phase->SpinTurns);
        const float currentCompletedTurns = std::floor(currentRatio * phase->SpinTurns);
        if (currentCompletedTurns > previousCompletedTurns)
        {
            // 一周ごとに同じ相手へ再び命中できるようにする。
            m_Character.m_MeleeHitObjectIds.clear();
        }
    }
    ApplySpinRotation();
    const LucianActionSettings* settings = GetCurrentActionSettings();
    if (settings)
    {
        return m_AttackMoveDirection * settings->MaxSpeed;
    }
    return Vector3::Zero;
}

// 回り終えたら、直進してきた方向を向いて戦闘待機へ戻る。
void LucianActionController::UpdateSpinAttack()
{
    if (IsPhaseFinished())
    {
        FaceSpinExit(m_AttackMoveDirection);
        FinishAction();
    }
}
