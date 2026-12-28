#include "Camera/FreeCameraController.h"

#include <algorithm>
#include <cmath>

#include "Input/InputActions.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

bool FreeCameraController::SetSettings(const FreeCameraControllerSettings& settings)
{
    if (!std::isfinite(settings.MoveSpeed) || settings.MoveSpeed < 0.0f ||
        !std::isfinite(settings.VerticalSpeed) || settings.VerticalSpeed < 0.0f ||
        !std::isfinite(settings.MouseRadiansPerPixel) || settings.MouseRadiansPerPixel < 0.0f ||
        !std::isfinite(settings.GamepadRadiansPerSecond) || settings.GamepadRadiansPerSecond < 0.0f ||
        !std::isfinite(settings.MinPitchDegrees) || !std::isfinite(settings.MaxPitchDegrees) ||
        settings.MinPitchDegrees <= -89.0f || settings.MaxPitchDegrees >= 89.0f ||
        settings.MinPitchDegrees > settings.MaxPitchDegrees)
    {
        return false;
    }
    m_Settings = settings;
    m_Pitch = std::clamp(
        m_Pitch,
        DirectX::XMConvertToRadians(settings.MinPitchDegrees),
        DirectX::XMConvertToRadians(settings.MaxPitchDegrees));
    return true;
}

bool FreeCameraController::SetAngles(float yawDegrees, float pitchDegrees)
{
    if (!std::isfinite(yawDegrees) || !std::isfinite(pitchDegrees)) return false;

    m_Yaw = std::remainder(DirectX::XMConvertToRadians(yawDegrees), DirectX::XM_2PI);
    m_Pitch = DirectX::XMConvertToRadians(std::clamp(
        pitchDegrees,
        m_Settings.MinPitchDegrees,
        m_Settings.MaxPitchDegrees));
    return true;
}

// ===== 開始 =====

void FreeCameraController::ResetFromCamera(const Camera& camera)
{
    Vector3 direction = camera.GetTarget() - camera.GetPosition();
    if (direction.LengthSquared() < 1.0e-6f)
    {
        direction = Vector3::UnitZ;
    }
    direction.Normalize();
    m_Yaw = std::atan2(direction.x, direction.z);
    m_Pitch = std::clamp(
        std::asin(std::clamp(direction.y, -1.0f, 1.0f)),
        DirectX::XMConvertToRadians(m_Settings.MinPitchDegrees),
        DirectX::XMConvertToRadians(m_Settings.MaxPitchDegrees));
}

// ===== 毎フレーム =====

void FreeCameraController::Update(Camera& camera, float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f)
    {
        return;
    }
    Vector3 lookDelta = Vector3::Zero;
    Vector3 look = Vector3::Zero;
    Vector3 move = Vector3::Zero;
#if defined(_DEBUG)
    float moveMultiplier = 1.0f;
#endif
    if (const std::shared_ptr<InputActions> input = InputActions::GetInstance())
    {
        lookDelta = input->GetValue(InputAction::CameraLookDelta);
        look = input->GetValue(InputAction::CameraLook, m_Settings.IsGamepadEnabled);
        move = input->GetValue(InputAction::CameraMove, m_Settings.IsGamepadEnabled);
#if defined(_DEBUG)
        // F1 のキーボード移動だけを加速する。撮影モードとパッドの速度は変えない。
        if (input->GetInputMode() == InputActions::InputMode::CameraOnly && input->IsDown(InputAction::EditorFast))
        {
            constexpr float kFastMultiplier = 5.0f;
            const Vector3 keyboard = input->GetValue(InputAction::CameraMove, false);
            if (keyboard != Vector3::Zero)
            {
                move = keyboard;
                moveMultiplier = kFastMultiplier;
            }
        }
#endif
    }
    // マウス差分は一フレーム分の距離なので、deltaTime を掛けない。
    const float yawDelta = lookDelta.x * m_Settings.MouseRadiansPerPixel +
        look.x * m_Settings.GamepadRadiansPerSecond * deltaTime;
    const float pitchDelta = lookDelta.y * m_Settings.MouseRadiansPerPixel +
        look.y * m_Settings.GamepadRadiansPerSecond * deltaTime;
    m_Yaw += m_Settings.IsXInverted ? -yawDelta : yawDelta;
    m_Pitch += m_Settings.IsYInverted ? -pitchDelta : pitchDelta;
    m_Yaw = std::remainder(m_Yaw, DirectX::XM_2PI);
    m_Pitch = std::clamp(
        m_Pitch,
        DirectX::XMConvertToRadians(m_Settings.MinPitchDegrees),
        DirectX::XMConvertToRadians(m_Settings.MaxPitchDegrees));

    const Vector3 viewForward = GetViewDirection();
    Vector3 flatForward(viewForward.x, 0.0f, viewForward.z);
    flatForward.Normalize();
    const Vector3 right = Vector3::Up.Cross(flatForward);
    // キーボードの斜め移動は等速にし、スティックの小さな入力は維持する。
    if (move.LengthSquared() > 1.0f)
    {
        move.Normalize();
    }
#if defined(_DEBUG)
    move *= moveMultiplier;
#endif
    const Vector3 movement = (right * move.x + flatForward * move.z) * m_Settings.MoveSpeed +
        Vector3::Up * move.y * m_Settings.VerticalSpeed;
    const Vector3 position = camera.GetPosition() + movement * deltaTime;
    camera.SetView(position, position + viewForward);
}

// ===== 細部 =====

Vector3 FreeCameraController::GetViewDirection() const
{
    return {std::sin(m_Yaw) * std::cos(m_Pitch), std::sin(m_Pitch),
            std::cos(m_Yaw) * std::cos(m_Pitch)};
}
