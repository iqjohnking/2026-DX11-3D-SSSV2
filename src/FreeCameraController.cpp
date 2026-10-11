#include "FreeCameraController.h"

#include <algorithm>
#include <cmath>

#include "InputActions.h"

using namespace DirectX::SimpleMath;

namespace
{
constexpr float kMouseRadiansPerPixel = 0.005f;
constexpr float kGamepadRadiansPerSecond = 2.2f;
constexpr float kPitchLimit = DirectX::XM_PIDIV2 - DirectX::XM_PI / 36.0f;
}

void FreeCameraController::ResetFromCamera(const Camera& camera)
{
    Vector3 direction = camera.GetTarget() - camera.GetPosition();
    direction.Normalize();
    m_Yaw = std::atan2(direction.x, direction.z);
    m_Pitch = std::clamp(std::asin(std::clamp(direction.y, -1.0f, 1.0f)), -kPitchLimit, kPitchLimit);
}

bool FreeCameraController::SetMoveSpeed(float speed)
{
    if (!std::isfinite(speed) || speed < 0.0f)
        return false;
    m_MoveSpeed = speed;
    return true;
}

void FreeCameraController::Update(Camera& camera, float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f)
        return;
    const auto input = InputActions::GetInstance();
    const Vector3 lookDelta = input->GetValue(InputAction::CameraLookDelta);
    // マウス差分は一フレーム分の距離なので、deltaTime を掛けない。
    m_Yaw += lookDelta.x * kMouseRadiansPerPixel;
    m_Pitch += lookDelta.y * kMouseRadiansPerPixel;
    const Vector3 look = input->GetValue(InputAction::CameraLook, m_GamepadEnabled);
    m_Yaw += look.x * kGamepadRadiansPerSecond * deltaTime;
    m_Pitch += look.y * kGamepadRadiansPerSecond * deltaTime;
    m_Yaw = std::remainder(m_Yaw, DirectX::XM_2PI);
    m_Pitch = std::clamp(m_Pitch, -kPitchLimit, kPitchLimit);

    const Vector3 viewForward = GetForward();
    Vector3 flatForward(viewForward.x, 0.0f, viewForward.z);
    flatForward.Normalize();
    const Vector3 right = Vector3::Up.Cross(flatForward);
    const Vector3 moveInput = input->GetValue(InputAction::CameraMove, m_GamepadEnabled);
    Vector3 move = right * moveInput.x + Vector3::Up * moveInput.y + flatForward * moveInput.z;
    // キーボードの斜め移動は等速にし、スティックの小さな入力は維持する。
    if (move.LengthSquared() > 1.0f)
        move.Normalize();
    const Vector3 position = camera.GetPosition() + move * m_MoveSpeed * deltaTime;
    camera.SetView(position, position + viewForward);
}

Vector3 FreeCameraController::GetForward() const
{
    return {std::sin(m_Yaw) * std::cos(m_Pitch), std::sin(m_Pitch),
            std::cos(m_Yaw) * std::cos(m_Pitch)};
}
