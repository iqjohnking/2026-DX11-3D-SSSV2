#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

bool LucianActionController::BeginJustEvade()
{
    if (!BeginActionAnimation(ActionState::JustEvade)) return false;

    InitializeActionState(ActionState::JustEvade);
    ResetForActionStart();
    m_CanContinueDashAsRun = false;
    m_HasRunIntent = false;
    BeginActionEvents(true);
    return true;
}

void LucianActionController::UpdateJustEvade()
{
    // 一枚の姿勢を保ち、スローの実時間と同じ進度で旋回する。
    ApplySpinRotation();
    if (IsPhaseFinished())
    {
        FinishAction();
    }
}
