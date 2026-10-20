#include "LucianActionController.h"

#include "LucianCharacter.h"

LucianActionController::Result LucianActionController::TryStartHeavyAttack(
    const DirectX::SimpleMath::Vector3& direction)
{
    if (m_PendingAction || IsExclusive(m_State) || !m_Character.GetMovement().IsGrounded())
        return Result::Rejected;

    if (!m_Character.m_Animation.PlayStateImmediately(LucianAnimationState::HeavyAttack))
        return Result::Rejected;
    StartActionExecution(State::HeavyAttack, direction);
    return Result::Started;
}

void LucianActionController::UpdateHeavyAttack()
{
    // 連段 C の時間上限は使わず、アニメーションを最後まで再生する。
    if (m_Character.m_Animation.HasFinished()) FinishAction();
}

void LucianActionController::HandleHeavyAttackEvent(const AnimationPlaybackEvent& event)
{
    const LucianActionSettings* settings = GetCurrentAttackSettings();
    if (!settings) return;
    HandleSwordAttackEvent(event, *settings);
}
