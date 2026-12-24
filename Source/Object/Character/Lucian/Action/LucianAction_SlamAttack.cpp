/// @file
/// @brief 連段 B の途中から出す叩きつけ。小さく跳んで剣を地面へ叩きつけ、衝撃波を起こす。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

// ===== 開始 =====

// 表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginSlamAttack(const DirectX::SimpleMath::Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::SlamAttack)) return false;

    InitializeActionState(ActionState::SlamAttack);
    m_HasRunIntent = false;
    ResetForActionStart();
    EnterSwordAttack(direction);
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====
// 移動は攻撃共用の MoveSwordAttack（LucianAction_AttackCommon.cpp）。

// 跳ぶ動きは素材だけが持ち、本体は接地したまま進む。衝撃波と揺れの時機は lucian.json の SlamAttack.events が決める。
void LucianActionController::UpdateSlamAttack(const Input&)
{
    if (IsPhaseFinished())
    {
        FinishAction();
    }
}
