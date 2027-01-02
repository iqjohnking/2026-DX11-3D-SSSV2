/// @file
/// @brief 地上の連段 A を開始し、揮刀から収刀へ進める。地上ダッシュからつながる攻撃にも使う。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

// ===== 開始 =====

// 表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginAttackA(const DirectX::SimpleMath::Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::AttackA)) return false;

    // 地上のダッシュ中に出した A はダッシュ攻撃：ダッシュの dashAttackDistance だけ前進し、今の速さから続けて踏み込む。
    // 煞車などダッシュが終わった後の A は通常の A。
    m_DashAttackDistance = 0.0f;
    if (m_ActionState == ActionState::DashForward || m_ActionState == ActionState::DashBackward)
    {
        const LucianActionSettings* dashSettings = m_Character.m_ActionSettings.Find(m_ActionState);
        m_DashAttackDistance = dashSettings ? dashSettings->DashAttackDistance : 0.0f;
    }
    InitializeActionState(ActionState::AttackA);
    m_HasRunIntent = false;
    ResetForActionStart();
    EnterSwordAttack(direction);
    // ダッシュの速さのうち攻撃方向の成分（符号付き）。後方ダッシュは後ろへ動いているので負になる。
    m_DashAttackStartSpeed = m_Character.GetMovement().GetVelocity().Dot(m_AttackMoveDirection);
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====
// 移動は攻撃共用の MoveSwordAttack（LucianAction_AttackCommon.cpp）。

// A の揮刀と収刀。開始条件・B への連段・取消・回転派生は lucian.json の AttackA.transitions が決める。
// 揮刀: Phaseの終わりで収刀Phaseへ進む（押し続けの回転派生は、規則が先に試す）。
void LucianActionController::UpdateAttackA(const Input&)
{
    if (!IsInRecovery())
    {
        if (IsPhaseFinished())
        {
            EnterPhase(1);
        }
        return;
    }
    if (GetCurrentPhaseElapsedSeconds() >= GetCurrentPhaseDurationSeconds())
    {
        FinishAction();
    }
}

// 揮刀後の収刀Animationを予告する。
void LucianActionController::SelectAttackARecoveryEarlyTransition(const Input&, EarlyTransitionTarget& earlyTransitionTarget) const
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
