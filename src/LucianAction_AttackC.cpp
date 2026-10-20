#include "LucianActionController.h"

#include "LucianCharacter.h"

bool LucianActionController::CanStartAttackC() const
{
    return m_State == State::AttackBRecovery || (m_State == State::AttackB && IsAttackComboReady());
}

// C は連段先がない。設定時間とクリップ時間の短い方で通常状態へ戻る。
void LucianActionController::UpdateAttackC()
{
    if (GetActionElapsedSeconds() >= GetActionDurationSeconds())
        FinishAction();
}

void LucianActionController::HandleAttackCEvent(const AnimationPlaybackEvent& event)
{
    HandleSwordAttackEvent(event, m_Character.m_ActionSettings.AttackC);
}
