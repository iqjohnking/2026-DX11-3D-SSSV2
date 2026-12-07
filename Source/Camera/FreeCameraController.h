#pragma once

#include "Camera/CameraControllerBase.h"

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

/// 開発ツールと Photo Mode で共用できる自由カメラ。各利用側が自身の実体を持つ。
class FreeCameraController final : public CameraControllerBase
{
public:
    void ResetFromCamera(const Camera& camera) override;
    void Update(Camera& camera, float deltaTime) override;
    const FreeCameraControllerSettings& GetSettings() const { return m_Settings; }
    bool SetSettings(const FreeCameraControllerSettings& settings);
    float GetYaw() const { return m_Yaw; }
    float GetPitch() const { return m_Pitch; }
    /// 水平角と俯角を度単位で指定する。
    bool SetAngles(float yawDegrees, float pitchDegrees);
    DirectX::SimpleMath::Vector3 GetViewDirection() const;

    FreeCameraControllerSettings m_Settings{};
    float m_Yaw = 0.0f;
    float m_Pitch = 0.0f;
};
