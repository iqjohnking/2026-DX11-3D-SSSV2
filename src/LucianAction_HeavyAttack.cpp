#include "LucianActionController.h"

#include "LucianCharacter.h"

bool LucianActionController::CanStartHeavyAttack() const
{
    return !IsExclusive(m_State) && m_Character.GetMovement().IsGrounded();
}

void LucianActionController::UpdateHeavyAttack()
{
    // 重攻撃自身の段階設定の長さで終える。
    if (IsPhaseFinished()) FinishAction();
}
