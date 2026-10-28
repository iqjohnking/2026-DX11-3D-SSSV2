#include "LucianActionController.h"

#include "LucianCharacter.h"

bool LucianActionController::IsHeavyAttackAllowed() const
{
    return !IsExclusive(m_State) && m_Character.GetMovement().IsGrounded();
}

// 溜めを放したら振りへ進み、振りが自身の段階設定の長さに達したら終える。
void LucianActionController::UpdateHeavyAttack()
{
    if (!IsPhaseFinished()) return;
    if (m_Phase == LucianPhase::Charge)
    {
        EnterPhase(1);
    }
    else
    {
        FinishAction();
    }
}
