/// @file
/// @brief 空中斬り三段の移動と着地時の終わり方を扱う。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <optional>

#include "Object/Character/Lucian/LucianCharacter.h"

using ActionState = LucianActionController::ActionState;
using Vector3 = DirectX::SimpleMath::Vector3;

// ===== 開始 =====

// 表示を切り替えてから正式な状態・時計・刀を準備する。三段で共用し、違いは設定だけに置く。
bool LucianActionController::BeginAirAttack(ActionState actionState, const Vector3& direction)
{
    if (!BeginActionAnimation(actionState)) return false;

    InitializeActionState(actionState);
    m_HasRunIntent = false;
    ResetForActionStart();
    EnterSwordAttack(direction);
    m_IsAirAttackHopRequested = false;
    // 一段目は連携の始まり。ジャスト回避の瞬間移動から出したときも、二段目へつなげるようにする。
    m_HasUsedAirAttack = true;
    m_HasUsedAirAttackB = actionState != ActionState::AirAttack;
    m_HasUsedAirAttackC = actionState == ActionState::AirAttackC;
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

// 振り終えたら通常状態へ戻り、空中待機で落ちる。途中の接地は CheckGroundAirAttack が終える。
void LucianActionController::UpdateAirAttack(const Input&)
{
    if (IsPhaseFinished())
    {
        FinishAction();
    }
}

// AirHop イベントで小さく跳ね上がり、落ちる間は FallSpeed を下降速度の上限にして、ほぼ同じ高さに留める。
// 開始前の水平の慣性は DecelerationSeconds で 0 まで落とし、その後は水平に動かない。入力は開始時の旋回だけに使う。
void LucianActionController::MoveAirAttack(MoveStep& step)
{
    CharacterMovementComponent& movement = m_Character.GetMovement();
    UpdateAttackTurnAndVelocity(0.0f, step.DeltaTime);
    // 跳ね上がりは上下速度を一度だけ置き換える。ジャンプではないため、ジャンプ回数とジャンプ表示には影響しない。
    std::optional<float> verticalVelocity;
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (phase && phase->FallSpeed > 0.0f && movement.GetVelocity().y <= -phase->FallSpeed)
    {
        verticalVelocity = -phase->FallSpeed;
    }
    const LucianActionSettings* settings = GetCurrentActionSettings();
    Vector3 horizontalVelocity = Vector3::Zero;
    if (settings && m_PhaseElapsedSeconds < settings->DecelerationSeconds)
    {
        // 前回の残り時間に対する割合を掛け、開始時の速さから一定の減速で止める。
        const float previousRemaining = settings->DecelerationSeconds - m_PreviousPhaseSeconds;
        horizontalVelocity = movement.GetVelocity() * ((settings->DecelerationSeconds - m_PhaseElapsedSeconds) / previousRemaining);
        horizontalVelocity.y = 0.0f;
    }
    if (m_IsAirAttackHopRequested && settings && settings->JumpVelocity > 0.0f)
    {
        verticalVelocity = settings->JumpVelocity;
    }
    m_IsAirAttackHopRequested = false;
    CharacterMovementComponent::MoveRequest request;
    request.HorizontalVelocity = horizontalVelocity;
    request.VerticalVelocity = verticalVelocity;
    movement.Update(m_Character, step.StageCollision, request, step.DeltaTime);
}

// 途中で接地したら中断し、この更新で着地へ移る。
bool LucianActionController::CheckGroundAirAttack(const MovementInput&)
{
    if (!m_Character.GetMovement().IsGrounded()) return true;

    FinishAction();
    return false;
}
