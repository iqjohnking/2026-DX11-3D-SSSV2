#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

// 開始：表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginAttackA()
{
    if (!BeginActionAnimation(ActionState::AttackA)) return false;
    InitializeActionState(ActionState::AttackA);
    m_CanDashStartRun = false;
    m_IsRunning = false;
    ResetActionTiming();
    // 入力方向へは振り向かず、開始時の正面を使う。
    EnterSwordAttack(DirectX::SimpleMath::Vector3::Zero);
    BeginActionEvents(true);
    return true;
}

// A の揮刀と収刀。開始条件・B への連段・取消・回転派生は lucian.json の AttackA.transitions が決める。
// 揮刀: 段階の終わりで収刀段階へ進む（押し続けの回転派生は、規則が先に試す）。
// 収刀: 通常移動は収刀の末尾（moveCancelTailSeconds）から許可する。
void LucianActionController::UpdateAttackA(const Input& input)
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

// 揮刀後の収刀表示を準備する。
void LucianActionController::PreviewAttackA(AnimationPreview& preview)
{
    if (!IsInRecovery())
    {
        preview.Animation.reset();
        const LucianActionSettings* settings = GetCurrentActionSettings();
        if (const LucianActionPhaseSettings* recovery = settings ? settings->FindPhase(ActionPhase::Recovery) : nullptr)
        {
            preview.Animation = recovery->Animation;
            preview.Phase = recovery;
            if (*preview.Animation != m_Character.m_Animation.GetState())
            {
                m_Character.m_Playbacks[static_cast<std::size_t>(*preview.Animation)] = recovery->Playback;
            }
        }
    }
}
