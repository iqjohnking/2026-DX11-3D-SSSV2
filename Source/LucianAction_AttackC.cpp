#include "LucianActionController.h"

#include "LucianCharacter.h"

// 開始：表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginAttackC(const DirectX::SimpleMath::Vector3& direction)
{
    if (!BeginActionAnimation(State::AttackC)) return false;
    InitializeActionState(State::AttackC);
    m_CanDashStartRun = false;
    m_IsRunning = false;
    ResetActionTiming();
    EnterSwordAttack(direction);
    BeginActionEvents(true);
    return true;
}

// C は連段先がない。取消と回転派生（押し続け）は lucian.json の AttackC.transitions が決める。
// 設定時間とクリップ時間の短い方で通常状態へ戻る。
void LucianActionController::UpdateAttackC()
{
    if (GetActionElapsedSeconds() >= GetActionDurationSeconds())
    {
        FinishAction();
    }
}

// 先行表示だけを選ぶ。押し続けの派生は、正式な接続規則の実行より先に動作を始めない。
void LucianActionController::PreviewAttackC(const Input& input, std::optional<LucianAnimationState>& next, const LucianActionPhaseSettings*& nextPhase)
{
    if (input.IsAttackHeld && !IsInRecovery())
    {
        const LucianActionSettings& spin = m_Character.m_ActionSettings.SpinAttack;
        next = GetActionAnimation(State::SpinAttack);
        nextPhase = spin.Phases.empty() ? nullptr : &spin.Phases.front();
    }
}
