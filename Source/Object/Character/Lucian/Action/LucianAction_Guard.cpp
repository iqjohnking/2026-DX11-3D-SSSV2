/// @file
/// @brief 押している間だけ構えるガード。押してから受付秒数の間は無敵で、攻撃が触れるとジャストパリィになる（LucianCharacter::OnJustParry）。その後に受けた時は LucianCharacter::GuardHit が扱う。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>

#include "Object/Character/Lucian/LucianCharacter.h"

using ActionState = LucianActionController::ActionState;
using Vector3 = DirectX::SimpleMath::Vector3;

// ===== 開始 =====

bool LucianActionController::BeginGuard()
{
    if (!BeginActionAnimation(ActionState::Guard)) return false;

    InitializeActionState(ActionState::Guard);
    ResetForActionStart();
    m_HasRunIntent = false;
    m_Character.SetMode(LucianCharacter::Mode::Combat);
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

void LucianActionController::UpdateGuard(const Input& input)
{
    // 短く押しても受付の長さが変わらないよう、受付が終わるまでは離しても構えを保つ。
    if (!input.IsGuardHeld && !IsJustParryWindowOpen())
    {
        FinishAction();
    }
}

// 構えの見た目とは関係なく、押してからのゲーム時間だけで決める。
bool LucianActionController::IsJustParryWindowOpen() const
{
    return IsGuarding() && GetCurrentPhaseElapsedSeconds() < m_Character.m_ActionSettings.GuardHit.JustParrySeconds;
}

void LucianActionController::FaceGuardedAttack(const Vector3& attackDirection)
{
    const Vector3 direction = m_Character.GetMovement().ConstrainAreaDirection(-attackDirection);
    if (HasDirection(direction))
    {
        FaceSpinExit(direction);
    }
}

// その場で、ロック中の敵か入力の方向へ向きを変える。
void LucianActionController::MoveGuard(MoveStep& step)
{
    m_PreviousMoveDirection = Vector3::Zero;
    const LucianActionSettings* settings = GetCurrentActionSettings();
    if (!settings) return;

    Vector3 direction = step.Input.Direction;
    if (const std::optional<Vector3> target = m_Character.GetLockOnTargetPosition())
    {
        direction = *target - m_Character.GetWorldPosition();
    }
    direction = m_Character.GetMovement().ConstrainAreaDirection(direction);
    if (!HasDirection(direction)) return;

    Vector3 rotation = m_Character.GetWorldRotation();
    const float angle = std::remainder(std::atan2(-direction.x, -direction.z) - rotation.y, DirectX::XM_2PI);
    const float maxAngle = DirectX::XMConvertToRadians(settings->TurnDegreesPerSecond) * step.DeltaTime;
    rotation.y += std::clamp(angle, -maxAngle, maxAngle);
    m_Character.SetWorldRotation(rotation);
}

// 終了先は予告しない。
void LucianActionController::SelectGuardEarlyTransition(const Input&, EarlyTransitionTarget& earlyTransitionTarget) const
{
    earlyTransitionTarget.Animation.reset();
}
