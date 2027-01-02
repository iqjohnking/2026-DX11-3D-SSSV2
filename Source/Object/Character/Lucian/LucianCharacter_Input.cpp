// LucianCharacter の入力の読み取り、移動方向の換算、行動を中断しない操作とロックオン。
#include "Object/Character/Lucian/LucianCharacter.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <vector>

#include "Camera/Camera.h"
#include "Input/InputActions.h"

namespace
{
    // 左スティックの倒し量がこの値より小さいと Walk、以上は Jog。速度は連続変化させない二段階。キーボードは常に 1。
    constexpr float kStickWalkMaxTilt = 0.45f;
    // ヒットストップ中に押しても、再開後に使う操作。
    constexpr InputAction kLatchedActions[] =
    {
        InputAction::Dash, InputAction::Jump, InputAction::LightAttack, InputAction::HeavyAttack,
        InputAction::PodProgram, InputAction::PodFireToggle, InputAction::LockOn
    };
}

void LucianCharacter::GetActionHints(std::vector<ActionHint>& outHints) const
{
    const std::shared_ptr<InputActions> actions = InputActions::GetInstance();
    const Vector3 moveInput = actions ? actions->GetValue(InputAction::Move) : Vector3::Zero;
    m_ActionController.GetActionHints(ReadActionInput(actions.get(), moveInput), outHints);
}

LucianCharacter::ActionResult LucianCharacter::TryStartAction(ActionState actionState, const DirectX::SimpleMath::Vector3& direction)
{
    return m_ActionController.TryStart(actionState, direction);
}

void LucianCharacter::LatchInputDuringHitStop()
{
    if (!IsInputEnabled() || m_IsActionPresentationActive) return;

    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    if (!input) return;

    for (const InputAction action : kLatchedActions)
    {
        if (input->IsPressed(action))
        {
            m_LatchedActions.push_back(action);
        }
    }
}

bool LucianCharacter::IsActionPressed(const InputActions& input, InputAction action) const
{
    return input.IsPressed(action) || std::ranges::find(m_LatchedActions, action) != m_LatchedActions.end();
}

LucianActionController::Input LucianCharacter::ReadActionInput(const InputActions* input, const Vector3& moveInput) const
{
    if (m_IsActionPresentationActive) return m_PresentationInput;

    LucianActionController::Input result;
    if (!IsInputEnabled() || !input)
    {
        // 演出で出した技は、決めた秒数だけ押し続けたことにする。
        result.IsHeavyAttackHeld = m_PresentationHoldRemainingSeconds > 0.0f;
        return result;
    }

    result.Direction = GetMoveDirection(moveInput);
    result.IsDashHeld = input->IsDown(InputAction::Dash);
    // 浅いスティックは Walk 扱い。Dash 中と走行を引き継いでいる間は走行を維持する。
    const float moveTilt = moveInput.Length();
    const bool isStickWalk = moveTilt > 0.0f && moveTilt < kStickWalkMaxTilt && !result.IsDashHeld && !m_ActionController.HasRunIntent();
    result.IsWalkRequested = input->IsDown(InputAction::Walk) || isStickWalk;
    result.IsDashPressed = IsActionPressed(*input, InputAction::Dash);
    result.IsJumpPressed = IsActionPressed(*input, InputAction::Jump);
    result.IsJumpHeld = input->IsDown(InputAction::Jump);
    result.IsLightAttackPressed = IsActionPressed(*input, InputAction::LightAttack);
    result.IsHeavyAttackPressed = IsActionPressed(*input, InputAction::HeavyAttack);
    result.IsLightAttackHeld = input->IsDown(InputAction::LightAttack);
    result.IsHeavyAttackHeld = input->IsDown(InputAction::HeavyAttack);
    result.IsGuardHeld = input->IsDown(InputAction::Guard);
    result.IsPodProgramPressed = IsActionPressed(*input, InputAction::PodProgram);
    return result;
}

void LucianCharacter::UpdateAreaMovementInput(const Vector3& input, float deltaTime)
{
    if (!IsInputEnabled() || !IsAlive() || input.LengthSquared() <= 1.0e-6f)
    {
        m_DirectionHoldRemaining = 0.0f;
        m_LastMoveInput = Vector3::Zero;
        m_LastMoveDirection = Vector3::Zero;
        return;
    }
    m_DirectionHoldRemaining = std::max(0.0f, m_DirectionHoldRemaining - deltaTime);
    if (m_DirectionHoldRemaining > 0.0f)
    {
        Vector3 direction = input;
        direction.Normalize();
        Vector3 held = m_HeldMoveInput;
        held.Normalize();
        const float dot = std::clamp(direction.Dot(held), -1.0f, 1.0f);
        if (std::acos(dot) > DirectX::XMConvertToRadians(GetMovement().GetAreaMovementSettings().DirectionHoldBreakAngleDegrees))
        {
            m_DirectionHoldRemaining = 0.0f;
        }
    }
    m_LastMoveInput = input;
    m_LastMoveDirection = GetLocomotionMoveDirection(GetMoveDirection(input));
}

Vector3 LucianCharacter::GetMoveDirection(const Vector3& input) const
{
    if (!IsInputEnabled() || !IsAlive()) return Vector3::Zero;

    return GetMovement().ConstrainAreaDirection(BuildMoveDirection(input));
}

Vector3 LucianCharacter::GetLocomotionMoveDirection(const Vector3& inputDirection) const
{
    // 操作を止めているタイトルでも、演出から渡された歩行方向は使う。
    if (!IsAlive() || (!IsInputEnabled() && !m_IsActionPresentationActive)) return Vector3::Zero;

    const CharacterMovementComponent& movement = GetMovement();
    if (m_DirectionHoldRemaining > 0.0f && !movement.GetAreaMovementSettings().RailPathPoints.empty())
    {
        const Vector3 position = GetWorldPosition();
        const Vector3 forward = movement.GetRailPathDirection(position, 1.0f);
        const Vector3 backward = movement.GetRailPathDirection(position, -1.0f);
        const float forwardAmount = m_HeldMoveDirection.Dot(forward);
        const float backwardAmount = m_HeldMoveDirection.Dot(backward);
        if (std::max(forwardAmount, backwardAmount) <= 1.0e-6f)
        {
            return inputDirection;
        }
        return (forwardAmount >= backwardAmount) ? forward : backward;
    }
    const Vector3 direction = (m_DirectionHoldRemaining > 0.0f) ? m_HeldMoveDirection : inputDirection;
    return movement.ConstrainAreaDirection(direction);
}

Vector3 LucianCharacter::BuildMoveDirection(const Vector3& input) const
{
    const AreaMovementSettings& area = GetMovement().GetAreaMovementSettings();
    if (!area.RailPathPoints.empty())
    {
        return GetMovement().GetRailPathDirection(GetWorldPosition(), input.x);
    }
    if (area.Mode == AreaMovementMode::SideAxis && area.IsSideAxisHorizontalInputEnabled)
    {
        return area.MoveAxis * input.x;
    }
    if (area.Mode != AreaMovementMode::Free3D)
    {
        return {input.x, 0.0f, input.z};
    }
    Vector3 forward(0.0f, 0.0f, 1.0f);
    if (const std::optional<float> movementYaw = GetGameplayMovementYaw())
    {
        // カメラの追従遅れで LookAt が傾いても、移動の左右を曲げない。
        // 俯角を使わず、真下に近い視点でも水平の基準を保つ。
        forward = {std::sin(*movementYaw), 0.0f, std::cos(*movementYaw)};
    }
    else if (const Camera* camera = GetGameplayCamera())
    {
        forward = camera->GetTarget() - camera->GetPosition();
        forward.y = 0.0f;
        if (forward.LengthSquared() > 1.0e-6f)
        {
            forward.Normalize();
        }
        else
        {
            forward = Vector3(0.0f, 0.0f, 1.0f);
        }
    }
    return forward * input.z + Vector3(forward.z, 0.0f, -forward.x) * input.x;
}

// 排他Actionと独立した装備操作・対話・ロックオン。
void LucianCharacter::UpdateIndependentInput(float deltaTime)
{
    if (!IsInputEnabled())
    {
        UpdateSelfDestructInput(false, false, deltaTime);
        return;
    }
    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    if (!input) return;

    if (IsActionPressed(*input, InputAction::PodFireToggle))
    {
        m_Drone.TryToggleContinuousFire();
    }
    if (input->IsPressed(InputAction::Interact))
    {
        TryInteract();
    }
    std::optional<DirectX::SimpleMath::Vector2> switchDirection;
    int wheelStep = 0;
    if (GetMovement().GetAreaMovementSettings().Mode == AreaMovementMode::Free3D && GetLockOnTargetPosition().has_value())
    {
        switchDirection = input->GetLockTargetSwitchDirection(m_LockOn.GetSettings().SwitchStickDeadZone);
        wheelStep = input->GetLockTargetWheelStep();
    }
    if (input->IsPressed(InputAction::CameraReset))
    {
        m_LockOn.Clear();
    }
    else if (switchDirection.has_value())
    {
        TryChangeLockOnTarget(*switchDirection);
    }
    else if (wheelStep != 0)
    {
        TryCycleLockOnTarget(wheelStep < 0);
    }
    else if (IsActionPressed(*input, InputAction::LockOn))
    {
        TryToggleLockOn();
    }
    UpdateSelfDestructInput(input->IsDown(InputAction::SelfDestruct), input->IsReleased(InputAction::SelfDestruct), deltaTime);
}

void LucianCharacter::UpdateLockOn(float realDeltaTime)
{
    const bool hasTargetExpired = m_LockOn.Update(GetGameplayCamera(), realDeltaTime);
    if (hasTargetExpired)
    {
        m_ActionController.ClearBufferedAction();
    }
}

std::optional<Vector3> LucianCharacter::GetLockOnTargetPosition() const
{
    return m_LockOn.GetTargetPosition();
}

std::optional<Vector3> LucianCharacter::GetLockOnCandidatePosition() const
{
    if (!IsAlive() || !IsInputEnabled()) return std::nullopt;
    return m_LockOn.GetCandidatePosition(GetGameplayCamera());
}

LucianCharacter::ActionResult LucianCharacter::TryInteract()
{
    if (!IsAlive() || !IsInputEnabled()) return ActionResult::Rejected;

    // 未実装。所属シーンから近くの対話・操作対象を探し、その対象へ要求する。
    return ActionResult::NotImplemented;
}

LucianCharacter::ActionResult LucianCharacter::TryToggleLockOn()
{
    if (!IsAlive() || !IsInputEnabled()) return ActionResult::Rejected;

    const bool hasChanged = m_LockOn.Toggle(GetGameplayCamera());
    if (hasChanged)
    {
        return ActionResult::Started;
    }
    return ActionResult::Rejected;
}

LucianCharacter::ActionResult LucianCharacter::TryChangeLockOnTarget(const DirectX::SimpleMath::Vector2& switchDirection)
{
    if (!IsAlive() || !IsInputEnabled()) return ActionResult::Rejected;

    const bool hasChanged = m_LockOn.ChangeTarget(switchDirection, GetGameplayCamera());
    if (hasChanged)
    {
        return ActionResult::Started;
    }
    return ActionResult::Rejected;
}

LucianCharacter::ActionResult LucianCharacter::TryCycleLockOnTarget(bool isReversed)
{
    if (!IsAlive() || !IsInputEnabled()) return ActionResult::Rejected;

    return m_LockOn.ChangeTargetInOrder(isReversed, GetGameplayCamera()) ? ActionResult::Started : ActionResult::Rejected;
}

void LucianCharacter::UpdateSelfDestructInput(bool isHeld, bool isReleased, float deltaTime)
{
    (void)isHeld;
    (void)isReleased;
    (void)deltaTime;
    // 未実装。長押し成立時に TryStartAction(SelfDestruct) を一度だけ要求する。
}
