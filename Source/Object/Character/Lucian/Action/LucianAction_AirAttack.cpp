/// @file
/// @brief 空中斬りの回転、移動と着地時の終わり方を扱う。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <cmath>
#include <optional>

#include "Object/Character/Lucian/LucianCharacter.h"

using Vector3 = DirectX::SimpleMath::Vector3;

// ===== 開始 =====

// 表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginAirAttack()
{
    if (!BeginActionAnimation(ActionState::AirAttack)) return false;

    InitializeActionState(ActionState::AirAttack);
    m_HasRunIntent = false;
    ResetForActionStart();
    // 入力方向へは振り向かず、開始時の正面を使う。
    EnterSwordAttack(DirectX::SimpleMath::Vector3::Zero);
    m_IsAirAttackHopRequested = true;
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

// 回り終えたら通常状態へ戻り、空中待機で落ちる。途中の接地は CheckGroundAirAttack が終える。
void LucianActionController::UpdateAirAttack(const Input& input)
{
    if (IsPhaseFinished())
    {
        FaceSpinExit(m_Character.GetLocomotionMoveDirection(input.Direction));
        FinishAction();
    }
}

// 小さく跳ね上がり、固定姿勢のまま水平に回る。水平速度は開始前の慣性を保ち（ロック中は敵の方向へ置き換え）、入力では変えない。
void LucianActionController::MoveAirAttack(MoveStep& step)
{
    CharacterMovementComponent& movement = m_Character.GetMovement();
    ApplySpinRotation();
    Vector3 velocity = movement.GetVelocity();
    velocity.y = 0.0f;
    // 跳ね上がりは上下速度を一度だけ置き換える。ジャンプではないため、ジャンプ回数とジャンプ表示には影響しない。
    std::optional<float> verticalVelocity;
    if (m_IsAirAttackHopRequested)
    {
        constexpr float kHopVelocityNearZero = 0.001f;
        const LucianActionSettings& settings = m_Character.m_ActionSettings.AirAttack;
        const float hopVelocity = settings.JumpVelocity * m_AirAttackHopScale;
        if (std::abs(hopVelocity) <= kHopVelocityNearZero)
        {
            m_AirAttackHopScale = 0.0f;
        }
        else
        {
            verticalVelocity = hopVelocity;
            m_AirAttackHopScale *= settings.HopDecay;
            // ロック中は跳ね上がりと同じ速さで敵へ寄る。慣性に足すと連続で加速するため、置き換える。
            if (const std::optional<Vector3> target = m_Character.GetLockOnTargetPosition())
            {
                Vector3 toTarget = *target - m_Character.GetWorldPosition();
                toTarget.y = 0.0f;
                toTarget = movement.ConstrainAreaDirection(toTarget);
                if (HasDirection(toTarget))
                {
                    toTarget.Normalize();
                    velocity = toTarget * std::abs(hopVelocity);
                }
            }
        }
    }
    m_IsAirAttackHopRequested = false;
    CharacterMovementComponent::MoveRequest request;
    request.HorizontalVelocity = velocity;
    request.VerticalVelocity = verticalVelocity;
    movement.Update(m_Character, step.StageCollision, request, step.DeltaTime);
}

// 回転中に接地したら中断し、この更新で着地へ移る。着地の向きは移動入力の方向（ワールド座標）へ揃える。
bool LucianActionController::CheckGroundAirAttack(const MovementInput& movementInput)
{
    if (!m_Character.GetMovement().IsGrounded()) return true;

    FaceSpinExit(movementInput.Direction);
    FinishAction();
    return false;
}
