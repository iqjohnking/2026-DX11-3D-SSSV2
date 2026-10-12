#pragma once

#include <cstdint>
#include "CameraControllerBase.h"
#include "CameraArm.h"

class GameObjectCollection;
class CollisionSystem;

struct GameplayCameraControllerSettings
{
    float YawSpeedDegrees = 120.0f;
    float PitchSpeedDegrees = 90.0f;
    float MouseRadiansPerPixel = 0.005f;
    float MinPitchDegrees = -75.0f;
    float MaxPitchDegrees = 75.0f;
    float InitialPitchDegrees = 12.0f;
    bool InvertX = false;
    bool InvertY = false;
    // 注視点は Arm の支点と独立したワールド座標オフセット。
    DirectX::SimpleMath::Vector3 LookAtOffset{0.0f, 1.0f, 0.0f};
};

// 場面が所有する第三者視点。追従対象は Id で毎回探し、削除後のポインターを保持しない。
class GameplayCameraController final : public CameraControllerBase
{
public:
    GameplayCameraController(const GameObjectCollection& objects, const CollisionSystem& collision,
        std::uint64_t targetId);
    void ResetFromCamera(const Camera& camera) override;
    void Update(Camera& camera, float deltaTime) override;

    const GameplayCameraControllerSettings& GetSettings() const { return m_Settings; }
    bool SetSettings(const GameplayCameraControllerSettings& settings);
    float GetYaw() const { return m_Yaw; }
    float GetPitch() const { return m_Pitch; }
    bool SetAngles(float yawDegrees, float pitchDegrees);
    void ResetBehindTarget() { m_ResetBehindTarget = true; }
    CameraArm& GetArm() { return m_Arm; }
    const CameraArm& GetArm() const { return m_Arm; }

private:
    const GameObjectCollection& m_Objects;
    const CollisionSystem& m_Collision;
    std::uint64_t m_TargetId;
    GameplayCameraControllerSettings m_Settings{};
    CameraArm m_Arm{};
    float m_Yaw = 0.0f;
    float m_Pitch = 0.0f;
    bool m_ResetBehindTarget = true;
};
