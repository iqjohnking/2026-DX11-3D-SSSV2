#include "Object/Character/Lucian/Action/LucianActionController.h"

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
    ApplySpinRotation();
    const LucianActionSettings* settings = GetCurrentActionSettings();
    return settings ? m_AttackMoveDirection * settings->MaxSpeed : Vector3::Zero;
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
