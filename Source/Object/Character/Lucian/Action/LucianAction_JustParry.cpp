/// @file
/// @brief ジャストパリィに成功した後の待機。スローの間だけ構えを保ち、反撃の入力を待つ。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <utility>

#include "Object/Character/Lucian/LucianCharacter.h"

using ActionState = LucianActionController::ActionState;
using Vector3 = DirectX::SimpleMath::Vector3;

// ===== 開始 =====

bool LucianActionController::BeginJustParry()
{
    // ガードの構えの続きなので、先頭へ戻さない。
    if (!BeginActionAnimation(ActionState::JustParry, false)) return false;

    InitializeActionState(ActionState::JustParry);
    ResetForActionStart();
    m_HasRunIntent = false;
    m_IsParryShotEnabled = std::exchange(m_IsParryShotRequested, false);
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

void LucianActionController::UpdateJustParry(const Input&)
{
    if (IsPhaseFinished())
    {
        FinishAction();
    }
}

void LucianActionController::FaceParriedAttack(const Vector3& attackDirection)
{
    if (m_ParryTurnRemainingSeconds > 0.0f)
    {
        m_PendingParryDirections.push_back(attackDirection);
        return;
    }
    FaceGuardedAttack(attackDirection);
    m_ParryTurnRemainingSeconds = m_Character.m_ActionSettings.JustParrySlowMotion.TurnIntervalSeconds;
}

// 待機を離れたら残りは向かず、次に弾いた時はすぐに向けるようにする。
void LucianActionController::UpdateParryTurns(float realDeltaTime)
{
    if (m_ActionState != ActionState::JustParry)
    {
        m_PendingParryDirections.clear();
        m_ParryTurnRemainingSeconds = 0.0f;
        return;
    }
    m_ParryTurnRemainingSeconds = std::max(m_ParryTurnRemainingSeconds - realDeltaTime, 0.0f);
    if (m_ParryTurnRemainingSeconds > 0.0f || m_PendingParryDirections.empty()) return;

    const Vector3 attackDirection = m_PendingParryDirections.front();
    m_PendingParryDirections.erase(m_PendingParryDirections.begin());
    FaceParriedAttack(attackDirection);
}

// その場に留まる。
void LucianActionController::MoveJustParry(MoveStep&)
{
    m_PreviousMoveDirection = Vector3::Zero;
}
