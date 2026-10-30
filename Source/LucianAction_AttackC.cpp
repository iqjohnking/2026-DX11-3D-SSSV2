#include "LucianActionController.h"

#include "LucianCharacter.h"

// C は連段先がない。取消と回転派生（押し続け）は lucian.json の AttackC.transitions が決める。
// 設定時間とクリップ時間の短い方で通常状態へ戻る。
void LucianActionController::UpdateAttackC(const Input& input)
{
    (void)input;
    if (GetActionElapsedSeconds() >= GetActionDurationSeconds())
    {
        FinishAction();
    }
}
