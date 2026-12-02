#include "Object/Character/PlayableCharacterBase.h"

#include <algorithm>
#include <cmath>

#include "Camera/Camera.h"

#include "Input/InputActions.h"

using namespace DirectX::SimpleMath;

void PlayableCharacterBase::ApplyAreaMovementSettings(const AreaMovementSettings& settings, bool isCameraMovementBasisChanged)
{
    CharacterMovementComponent& movement = GetMovement();
    const AreaMovementSettings& previous = movement.GetAreaMovementSettings();
    // Free3D では移動設定が同じでも、カメラが変わると入力に対応するワールド方向が変わる。
    const bool isFreeMoveBasisChanged = settings.Mode == AreaMovementMode::Free3D && isCameraMovementBasisChanged;
    if (previous == settings && !isFreeMoveBasisChanged) return;

    // 左右入力を軸に割り当てる区画が続くときは、入力を離さずに次の軸へ移れる。
    const bool isHorizontalInputContinued = previous.Mode == AreaMovementMode::SideAxis &&
        previous.IsSideAxisHorizontalInputEnabled && settings.Mode == AreaMovementMode::SideAxis &&
        settings.IsSideAxisHorizontalInputEnabled;
    movement.ApplyAreaMovementSettings(settings);
    m_DirectionHoldRemaining = 0.0f;
    if (!isHorizontalInputContinued && m_LastMoveInput.LengthSquared() > 1.0e-6f && m_LastMoveDirection.LengthSquared() > 1.0e-6f)
    {
        m_HeldMoveInput = m_LastMoveInput;
        m_HeldMoveDirection = m_LastMoveDirection;
        m_DirectionHoldRemaining = settings.DirectionHoldSeconds;
    }
}

void PlayableCharacterBase::UpdateAreaMovementInput(float deltaTime)
{
    Vector3 input = Vector3::Zero;
    if (const std::shared_ptr<InputActions> actions = InputActions::GetInstance())
    {
        input = actions->GetValue(InputAction::Move);
    }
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
    m_LastMoveDirection = GetLocomotionMoveDirection(GetMoveDirection());
}

DirectX::SimpleMath::Vector3 PlayableCharacterBase::GetMoveDirection() const
{
    if (!IsInputEnabled() || !IsAlive()) return Vector3::Zero;

    return GetMovement().ConstrainAreaDirection(BuildMoveDirection());
}

Vector3 PlayableCharacterBase::GetLocomotionMoveDirection(const Vector3& inputDirection) const
{
    if (!IsInputEnabled() || !IsAlive()) return Vector3::Zero;

    // 方向保持は歩行だけに使い、攻撃・回避の新しい方向入力は置き換えない。
    const CharacterMovementComponent& movement = GetMovement();
    if (m_DirectionHoldRemaining > 0.0f && !movement.GetAreaMovementSettings().RailPathPoints.empty())
    {
        const Vector3 position = GetTransform().GetPosition();
        const Vector3 forward = movement.GetRailPathDirection(position, 1.0f);
        const Vector3 backward = movement.GetRailPathDirection(position, -1.0f);
        const float forwardAmount = m_HeldMoveDirection.Dot(forward);
        const float backwardAmount = m_HeldMoveDirection.Dot(backward);
        if (std::max(forwardAmount, backwardAmount) <= 1.0e-6f)
        {
            return inputDirection;
        }
        const Vector3 heldDirection = (forwardAmount >= backwardAmount) ? forward : backward;
        return heldDirection;
    }
    const Vector3 direction = (m_DirectionHoldRemaining > 0.0f) ? m_HeldMoveDirection : inputDirection;
    return GetMovement().ConstrainAreaDirection(direction);
}

DirectX::SimpleMath::Vector3 PlayableCharacterBase::BuildMoveDirection() const
{
    using namespace DirectX::SimpleMath;
    Vector3 input = Vector3::Zero;
    if (const std::shared_ptr<InputActions> actions = InputActions::GetInstance())
    {
        input = actions->GetValue(InputAction::Move);
    }
    const AreaMovementSettings& area = GetMovement().GetAreaMovementSettings();
    if (!area.RailPathPoints.empty())
    {
        return GetMovement().GetRailPathDirection(GetTransform().GetPosition(), input.x);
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
    if (m_GameplayMovementYaw)
    {
        // カメラの追従遅れで LookAt が傾いても、移動の左右を曲げない。
        // 俯角を使わず、真下に近い視点でも水平の基準を保つ。
        forward = {std::sin(*m_GameplayMovementYaw), 0.0f, std::cos(*m_GameplayMovementYaw)};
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
