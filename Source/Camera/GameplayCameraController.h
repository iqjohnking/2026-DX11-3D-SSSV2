#pragma once

#include <memory>
#include "Camera/CameraControllerBase.h"
#include "Camera/AreaCameraSettings.h"
#include "Camera/CameraArm.h"
#include "Core/Preferences/PlayerPreferences.h"

class ObjectManager;
class CollisionSystem;
class PlayableCharacterBase;

// カメラ Manager が所有する第三者視点。追従対象は弱参照で観察する。
class GameplayCameraController final : public CameraControllerBase
{
public:
    GameplayCameraController(
        const ObjectManager& objects,
        const CollisionSystem& collision,
        std::weak_ptr<PlayableCharacterBase> target);
    void ResetFromCamera(const Camera& camera) override;
    void Update(Camera& camera, float deltaTime) override;
    // 検証に失敗した場合は、設定と補間状態を変更しない。
    static bool IsValidAreaCameraSettings(const AreaCameraSettings& settings);
    bool ApplyAreaCameraSettings(const AreaCameraSettings& settings);
    AreaCameraSettings GetAreaCameraSettings() const;
    bool IsFieldOfViewTransitionActive() const { return m_IsFovTransition; }

    void SetPlayerPreferences(const PlayerPreferencesData& preferences) { m_PlayerPreferences = preferences; }
    const GameplayCameraControllerSettings& GetSettings() const { return m_Settings; }
    bool SetSettings(const GameplayCameraControllerSettings& settings);
    float GetYaw() const { return m_Yaw; }
    float GetPitch() const { return m_Pitch; }
    bool SetAngles(float yawDegrees, float pitchDegrees);
    void ResetBehindTarget() { m_IsResetBehindTarget = true; }
    CameraArm& GetArm() { return m_Arm; }
    const CameraArm& GetArm() const { return m_Arm; }

private:
    const ObjectManager& m_Objects;
    const CollisionSystem& m_Collision;
    std::weak_ptr<PlayableCharacterBase> m_Target;
    GameplayCameraControllerSettings m_Settings{};
    PlayerPreferencesData m_PlayerPreferences{};
    CameraArm m_Arm{};
    float m_Yaw = 0.0f;
    float m_Pitch = 0.0f;
    bool m_IsResetBehindTarget = true;
    // 解除後も通常の注視方向へ戻り終えるまで補間する。
    bool m_IsLockLookTransition = false;
    // 通常の視線との差。解除中は入力に関係なく 0 へ戻す。
    DirectX::SimpleMath::Vector2 m_LockLookOffset{};
    // Area の通常長との差。解除後は 0 へ戻す。
    float m_LockArmLengthOffset = 0.0f;
    AreaCameraSettings m_AreaSettings{};
    DirectX::SimpleMath::Vector3 m_LookAheadOffset{};
    bool m_IsFovTransition = false;
};
