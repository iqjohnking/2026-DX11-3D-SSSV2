#include "LucianActionController.h"

#include "LucianCharacter.h"

// B の揮刀と収刀。開始条件・C への連段・取消・回転派生は lucian.json の AttackB.transitions が決める。
// 揮刀: 段階の終わりで収刀段階へ進む（押し続けの回転派生は、規則が先に試す）。
// 収刀: 通常移動は収刀の末尾（moveCancelTailSeconds）から許可する。
void LucianActionController::UpdateAttackB(const Input& input)
{
    if (!IsInRecovery())
    {
        if (IsPhaseFinished())
        {
            EnterPhase(1);
        }
        return;
    }
    const bool isFinished = GetActionElapsedSeconds() >= GetActionDurationSeconds();
    const bool isMoveCancel = !IsMovementLocked() && IsDirectionPresent(input.Direction);
    if (isFinished || isMoveCancel)
    {
        FinishAction();
    }
}
