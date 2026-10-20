#pragma once

#include <memory>
#include "CameraControllerBase.h"
#include "AreaCameraSettings.h"
#include "PlayerPreferences.h"

class ObjectManager;
class CollisionSystem;
class ObjectBase;

// 相機 Manager が所有する第三者視点。追従対象は弱参照で観察する。
class GameplayCameraController final : public CameraControllerBase
{
public:
    GameplayCameraController(
        const ObjectManager& objects,
        const CollisionSystem& collision,
        std::weak_ptr<ObjectBase> target);
    void ResetFromCamera(const Camera& camera) override;
    void Update(Camera& camera, float deltaTime) override;
    // 検証に失敗した場合は、設定と補間状態を変更しない。
    static bool IsValidAreaCameraSettings(const AreaCameraSettings& settings);
    bool ApplyAreaCameraSettings(const AreaCameraSettings& settings);
    AreaCameraSettings GetAreaCameraSettings() const;
    bool IsFieldOfViewTransitionActive() const { return m_FovTransition; }

    void SetPlayerPreferences(const PlayerPreferencesData& preferences) { m_PlayerPreferences = preferences; }
    const GameplayCameraControllerSettings& GetSettings() const { return m_Settings; }
    bool SetSettings(const GameplayCameraControllerSettings& settings);
    float GetYaw() const { return m_Yaw; }
    float GetPitch() const { return m_Pitch; }
    bool SetAngles(float yawDegrees, float pitchDegrees);
    void ResetBehindTarget() { m_ResetBehindTarget = true; }
    CameraArm& GetArm() { return m_Arm; }
    const CameraArm& GetArm() const { return m_Arm; }

private:
    const ObjectManager& m_Objects;
    const CollisionSystem& m_Collision;
    std::weak_ptr<ObjectBase> m_Target;
    GameplayCameraControllerSettings m_Settings{};
    PlayerPreferencesData m_PlayerPreferences{};
    CameraArm m_Arm{};
    float m_Yaw = 0.0f;
    float m_Pitch = 0.0f;
    bool m_ResetBehindTarget = true;
    AreaCameraSettings m_AreaSettings{};
    DirectX::SimpleMath::Vector3 m_LookAheadOffset{};
    bool m_FovTransition = false;
};
