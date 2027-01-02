/// @file
/// @brief ジャスト回避中の移動と専用の表示遷移を扱う。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

// ===== 開始 =====

void LucianActionController::FaceJustEvadeTarget()
{
    const CharacterBase* target = m_Character.FindJustEvadeTarget(m_HeavyCounterTargetId, LucianCharacter::EvadeTarget::Exact);
    if (!target) return;

    auto direction = target->GetWorldPosition() - m_Character.GetWorldPosition();
    direction.y = 0.0f;
    direction = m_Character.GetMovement().ConstrainAreaDirection(direction);
    if (HasDirection(direction))
    {
        FaceSpinExit(direction);
    }
}

bool LucianActionController::BeginJustEvade()
{
    if (!BeginActionAnimation(ActionState::JustEvade)) return false;

    m_WasJustEvadeAirborne = IsAirAction(m_ActionState);
    InitializeActionState(ActionState::JustEvade);
    ResetForActionStart();
    m_HasRunIntent = false;
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

void LucianActionController::UpdateJustEvade(const Input&)
{
    // 一枚の姿勢を保ち、スローの実時間と同じ進度で旋回する。
    ApplySpinRotation();
    if (IsPhaseFinished())
    {
        FinishAction();
    }
}

// その場で回るだけで、水平には動かない。
void LucianActionController::MoveJustEvade(MoveStep& step)
{
    m_PreviousMoveDirection = DirectX::SimpleMath::Vector3::Zero;
    CharacterMovementComponent::MoveRequest request;
    if (m_WasJustEvadeAirborne)
    {
        request.VerticalVelocity = 0.0f;
    }
    else
    {
        request.CanFallOffLedge = false;
    }
    m_Character.GetMovement().Update(m_Character, step.StageCollision, request, step.DeltaTime);
}

bool LucianActionController::CheckGroundJustEvade(const MovementInput& movementInput)
{
    return m_WasJustEvadeAirborne || CheckGroundForGroundAction(movementInput);
}

// 終了先は予告しない。
void LucianActionController::SelectJustEvadeEarlyTransition(const Input&, EarlyTransitionTarget& earlyTransitionTarget) const
{
    earlyTransitionTarget.Animation.reset();
}
