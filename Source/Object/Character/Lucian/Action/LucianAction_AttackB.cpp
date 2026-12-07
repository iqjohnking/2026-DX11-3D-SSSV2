/// @file
/// @brief 地上の連段 B を開始し、揮刀と収刀を進める。次の動作への接続は設定で選ぶ。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

// ===== 開始 =====

// 表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginAttackB(const DirectX::SimpleMath::Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::AttackB)) return false;

    InitializeActionState(ActionState::AttackB);
    m_HasRunIntent = false;
    ResetForActionStart();
    EnterSwordAttack(direction);
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====
// 移動は攻撃共用の MoveSwordAttack（LucianAction_AttackCommon.cpp）。

// B の揮刀と収刀。開始条件・C への連段・取消・回転派生は lucian.json の AttackB.transitions が決める。
// 揮刀: Phaseの終わりで収刀Phaseへ進む（押し続けの回転派生は、規則が先に試す）。
void LucianActionController::UpdateAttackB(const Input&)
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
void LucianActionController::SelectAttackBRecoveryEarlyTransition(const Input&, EarlyTransitionTarget& earlyTransitionTarget) const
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
