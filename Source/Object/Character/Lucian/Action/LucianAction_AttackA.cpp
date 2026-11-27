#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

// 開始：表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginAttackA(const DirectX::SimpleMath::Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::AttackA)) return false;

    // 地上の回避中に出した A は衝刺攻撃：回避の dashAttackDistance だけ前進し、今の速さから続けて踏み込む。
    // 煞車など回避が終わった後の A は通常の A。
    m_DashAttackDistance = 0.0f;
    if (m_ActionState == ActionState::DashForward || m_ActionState == ActionState::DashBackward)
    {
        const LucianActionSettings* dashSettings = m_Character.m_ActionSettings.Find(m_ActionState);
        m_DashAttackDistance = dashSettings ? dashSettings->DashAttackDistance : 0.0f;
    }
    InitializeActionState(ActionState::AttackA);
    m_CanContinueDashAsRun = false;
    m_HasRunIntent = false;
    ResetForActionStart();
    EnterSwordAttack(direction);
    // 回避の速さのうち攻撃方向の成分（符号付き）。後方回避は後ろへ動いているので負になる。
    m_DashAttackStartSpeed = m_Character.GetMovement().GetVelocity().Dot(m_AttackMoveDirection);
    BeginActionEvents(true);
    return true;
}

// A の揮刀と収刀。開始条件・B への連段・取消・回転派生は lucian.json の AttackA.transitions が決める。
// 揮刀: Phaseの終わりで収刀Phaseへ進む（押し続けの回転派生は、規則が先に試す）。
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
    const bool isFinished = GetCurrentPhaseElapsedSeconds() >= GetCurrentPhaseDurationSeconds();
    const bool isMoveCancel = !IsMovementLocked() && HasDirection(input.Direction);
    if (isFinished || isMoveCancel)
    {
        FinishAction();
    }
}

// 揮刀後の収刀Animationを予告する。
void LucianActionController::SelectAttackARecoveryEarlyTransition(EarlyTransitionTarget& earlyTransitionTarget) const
{
    if (IsInRecovery()) return;

    earlyTransitionTarget.Animation.reset();
    const LucianActionSettings* settings = GetCurrentActionSettings();
    if (!settings) return;

    const LucianActionPhaseSettings* recoveryPhase = settings->FindPhase(ActionPhase::Recovery);
    if (!recoveryPhase) return;

    earlyTransitionTarget.Animation = recoveryPhase->Animation;
    earlyTransitionTarget.PhaseSettings = recoveryPhase;
}
