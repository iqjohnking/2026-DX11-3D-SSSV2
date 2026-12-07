/// @file
/// @brief 子機を掴む動作を進め、掴んだ後の下降速度を制限する。入力の解放や着地で終える。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "Object/Character/Lucian/LucianCharacter.h"

using Vector3 = DirectX::SimpleMath::Vector3;

// ===== 開始 =====

// 掴む要求は正式状態を読む子機側へ渡し、ここではActionと時計を始める。
bool LucianActionController::BeginDroneHold()
{
    if (!BeginActionAnimation(ActionState::DroneHold)) return false;

    InitializeActionState(ActionState::DroneHold);
    ResetForActionStart();
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

// 跳躍を放したら子機を放す。接地は CheckGroundDroneHold、Medium／Heavy の被弾は OnKnockback が終える。
void LucianActionController::UpdateDroneHold(const Input& input)
{
    if (!input.IsJumpHeld)
    {
        FinishAction();
    }
}

// 子機が手に届くまでは通常の空中と同じく落ち、届いた後は FallSpeed を下降速度の上限にする。
// 水平は移動入力の方向へ進む。届くまでは掴む前の速さ、届いた後は MaxSpeed。
void LucianActionController::MoveDroneHold(MoveStep& step)
{
    CharacterMovementComponent& movement = m_Character.GetMovement();
    const LucianActionSettings& settings = m_Character.m_ActionSettings.DroneHold;
    const bool isDroneInHand = m_Character.m_Drone.IsInHand();
    Vector3 velocity = Vector3::Zero;
    if (step.Input.HasMoveInput)
    {
        Vector3 direction = step.Input.Direction;
        direction.y = 0.0f;
        direction.Normalize();
        velocity = direction * (isDroneInHand ? settings.MaxSpeed : m_LocomotionSpeed);
        // 向きは TurnDegreesPerSecond で移動方向へ回す。
        Vector3 rotation = m_Character.GetWorldRotation();
        const float maxTurn = DirectX::XMConvertToRadians(settings.TurnDegreesPerSecond) * step.DeltaTime;
        const float turnDelta = std::remainder(std::atan2(-direction.x, -direction.z) - rotation.y, DirectX::XM_2PI);
        rotation.y += std::clamp(turnDelta, -maxTurn, maxTurn);
        m_Character.SetWorldRotation(rotation);
    }
    // 上昇中は重力で減速し、FallSpeed より速く落ち始めたらその速さに抑える。
    std::optional<float> verticalVelocity;
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (isDroneInHand && phase && movement.GetVelocity().y <= -phase->FallSpeed)
    {
        verticalVelocity = -phase->FallSpeed;
    }
    CharacterMovementComponent::MoveRequest request;
    request.HorizontalVelocity = velocity;
    request.VerticalVelocity = verticalVelocity;
    movement.Update(m_Character, step.StageCollision, request, step.DeltaTime);
}

// 接地したら子機を放し、呼び出し元の通常状態選択で、この更新のうちに着地へ移る。
bool LucianActionController::CheckGroundDroneHold(const MovementInput&)
{
    if (!m_Character.GetMovement().IsGrounded()) return true;

    FinishAction();
    return false;
}
