#pragma once

#include "Camera/Camera.h"

/// 移動速度と、マウスのピクセル差分・パッドの入力から回転量への換算を持つ。
struct FreeCameraControllerSettings
{
    float MoveSpeed = 6.0f;
    float VerticalSpeed = 6.0f;
    float MouseRadiansPerPixel = 0.005f;
    float GamepadRadiansPerSecond = 2.2f;
    float MinPitchDegrees = -85.0f;
    float MaxPitchDegrees = 85.0f;
    bool IsXInverted = false;
    bool IsYInverted = false;
    bool IsGamepadEnabled = true;
};

/// F1 の編集と写真モードで使う自由カメラ。CameraManager が用途ごとに一つずつ持つ。
class FreeCameraController final
{
public:
    void ResetFromCamera(const Camera& camera);
    void Update(Camera& camera, float deltaTime);
    const FreeCameraControllerSettings& GetSettings() const { return m_Settings; }
    bool SetSettings(const FreeCameraControllerSettings& settings);
    float GetYaw() const { return m_Yaw; }
    float GetPitch() const { return m_Pitch; }
    /// 水平角と俯角を度単位で指定する。
    bool SetAngles(float yawDegrees, float pitchDegrees);
    DirectX::SimpleMath::Vector3 GetViewDirection() const;

private:
    FreeCameraControllerSettings m_Settings{};
    float m_Yaw = 0.0f;
    float m_Pitch = 0.0f;
};
