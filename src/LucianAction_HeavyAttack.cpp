#include "LucianActionController.h"

#include "LucianCharacter.h"

bool LucianActionController::CanStartHeavyAttack() const
{
    return !IsExclusive(m_State) && m_Character.GetMovement().IsGrounded();
}

// 蓄力を放したら揮刀へ進み、揮刀が自身の段階設定の長さに達したら終える。
void LucianActionController::UpdateHeavyAttack()
{
    if (!IsPhaseFinished()) return;
    if (m_Phase == LucianPhase::Charge) EnterPhase(1);
    else FinishAction();
}
