/// @file
/// @brief 地上の連段 C を開始し、指定時間または素材の終了で通常状態へ戻す。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

// ===== 開始 =====

// 表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginAttackC(const DirectX::SimpleMath::Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::AttackC)) return false;

    InitializeActionState(ActionState::AttackC);
    m_HasRunIntent = false;
    ResetForActionStart();
    EnterSwordAttack(direction);
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====
// 移動は攻撃共用の MoveSwordAttack（LucianAction_AttackCommon.cpp）。

// C は連段先がない。取消と回転派生（押し続け）は lucian.json の AttackC.transitions が決める。
// 設定時間とクリップ時間の短い方で通常状態へ戻る。
void LucianActionController::UpdateAttackC(const Input&)
{
    if (GetCurrentPhaseElapsedSeconds() >= GetCurrentPhaseDurationSeconds())
    {
        FinishAction();
    }
}
