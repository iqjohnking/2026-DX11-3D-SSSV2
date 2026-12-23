/// @file
/// @brief 連段の途中から出す切り上げ。構えの終わりまで重攻撃を押し続けると、敵と一緒に浮き上がる。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

using ActionState = LucianActionController::ActionState;
using Vector3 = DirectX::SimpleMath::Vector3;

// ===== 開始 =====

// 表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginLaunchAttack(const Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::LaunchAttack)) return false;

    InitializeActionState(ActionState::LaunchAttack);
    m_HasRunIntent = false;
    ResetForActionStart();
    EnterSwordAttack(direction);
    BeginActionEvents(true);
    return true;
}

// 構えの終わりの姿勢から、浮き上がる素材の振りへ続ける。向きは構えの間に決まっているため変えない。
bool LucianActionController::BeginLaunchRiseAttack()
{
    if (!BeginActionAnimation(ActionState::LaunchRiseAttack)) return false;

    InitializeActionState(ActionState::LaunchRiseAttack);
    ResetForActionStart();
    const LucianLaunchSettings& launch = m_Character.m_ActionSettings.Launch;
    // 上がり切った後は、動作が終わるまで同じ高さに留まる。
    m_Character.GetMovement().StartLift(launch.RiseHeight, launch.RiseSeconds, GetCurrentPhaseDurationSeconds() - launch.RiseSeconds);
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

// 構えが終わったら振りへ進む。押し続けていれば、その前に LaunchAttack.transitions の規則が LaunchRiseAttack へ移す。
void LucianActionController::UpdateLaunchAttack(const Input&)
{
    if (!IsPhaseFinished()) return;

    if (m_ActionPhase == LucianPhase::Charge)
    {
        EnterPhase(1);
        return;
    }
    FinishAction();
}

// 留まり終えたら通常の空中（AirIdle・重力・操作あり）へ戻す。
void LucianActionController::UpdateLaunchRiseAttack(const Input&)
{
    if (IsPhaseFinished())
    {
        FinishAction();
    }
}

// 高さは開始時の浮遊（StartLift）が決める。水平には動かない。
void LucianActionController::MoveLaunchRiseAttack(MoveStep& step)
{
    m_Character.GetMovement().Update(m_Character, step.StageCollision, {}, step.DeltaTime);
}
