#include "LucianActionController.h"

#include "LucianCharacter.h"

// 開始：表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginAttackA()
{
    if (!BeginActionAnimation(State::AttackA)) return false;
    InitializeActionState(State::AttackA);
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

// 先行表示だけを選ぶ。押し続けの派生は、正式な接続規則の実行より先に動作を始めない。
void LucianActionController::PreviewAttackA(const Input& input, std::optional<LucianAnimationState>& next, const LucianActionPhaseSettings*& nextPhase)
{
    if (input.IsAttackHeld && !IsInRecovery())
    {
        const LucianActionSettings& spin = m_Character.m_ActionSettings.SpinAttack;
        next = GetActionAnimation(State::SpinAttack);
        nextPhase = spin.Phases.empty() ? nullptr : &spin.Phases.front();
    }
    else if (!IsInRecovery())
    {
        next.reset();
        const LucianActionSettings* settings = GetCurrentSettings();
        if (const LucianActionPhaseSettings* recovery = settings ? settings->FindPhase(ActionPhase::Recovery) : nullptr)
        {
            next = recovery->Animation;
            nextPhase = recovery;
            if (*next != m_Character.m_Animation.GetState())
            {
                m_Character.m_Playbacks[static_cast<std::size_t>(*next)] = recovery->Playback;
            }
        }
    }
}
