#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

// 開始：表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginHeavyAttack(const DirectX::SimpleMath::Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::HeavyAttack)) return false;

    InitializeActionState(ActionState::HeavyAttack);
    m_CanContinueDashAsRun = false;
    m_HasRunIntent = false;
    ResetForActionStart();
    EnterSwordAttack(direction);
    BeginActionEvents(true);
    return true;
}

// 溜めを放したら振りへ進み、振りが自身の段階設定の長さに達したら終える。
void LucianActionController::UpdateHeavyAttack()
{
    if (!IsPhaseFinished()) return;

    if (m_ActionPhase == LucianPhase::Charge)
    {
        EnterPhase(1);
    }
    else
    {
        FinishAction();
    }
}

// Hold 段階を続ける入力。動作を始めたボタンが押され続けている間だけ true。
// Hold 段階を持てる動作は LucianActionSettingsSet::IsValid が限定する。Hold を許す動作を増やすときは、ここにその動作のボタンを追加する。
bool LucianActionController::IsHoldInputHeld(const Input& input) const
{
    switch (m_ActionState)
    {
    case ActionState::HeavyAttack: return input.IsHeavyAttackHeld;
    default: return false;
    }
}
