#pragma once

#include "CameraControllerBase.h"

// 開発ツールと Photo Mode で共用できる自由相機。各利用側が自身の実体を持つ。
class FreeCameraController final : public CameraControllerBase
{
public:
    void ResetFromCamera(const Camera& camera) override;
    void Update(Camera& camera, float deltaTime) override;
    float GetMoveSpeed() const { return m_MoveSpeed; }
    bool SetMoveSpeed(float speed);
    void SetGamepadEnabled(bool enabled) { m_GamepadEnabled = enabled; }

private:
    DirectX::SimpleMath::Vector3 GetForward() const;

    float m_MoveSpeed = 6.0f;
    float m_Yaw = 0.0f;
    float m_Pitch = 0.0f;
    bool m_GamepadEnabled = true;
};
