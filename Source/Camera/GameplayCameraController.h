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
    // 運鏡で一時的に変えた FOV も、区域の設定値として引き継がせないため遷移中に含める。
    bool IsFieldOfViewTransitionActive() const { return m_IsFovTransition || m_ShotFieldOfViewRadians != 0.0f; }

    void SetPlayerPreferences(const PlayerPreferencesData& preferences) { m_PlayerPreferences = preferences; }
    const GameplayCameraControllerSettings& GetSettings() const { return m_Settings; }
    bool SetSettings(const GameplayCameraControllerSettings& settings);
    float GetYaw() const { return m_Yaw; }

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
    // ボタンによる回正の途中。この間は視線の入力を受けず、開始時の角度から背後の角度へ補間する。
    bool m_IsResetTransition = false;
    float m_ResetElapsedSeconds = 0.0f;
    float m_ResetStartYaw = 0.0f;
    float m_ResetStartPitch = 0.0f;
    // 解除後も通常の注視方向へ戻り終えるまで補間する。
    bool m_IsLockLookTransition = false;
    // 通常の視線との差。解除中は入力に関係なく 0 へ戻す。
    DirectX::SimpleMath::Vector2 m_LockLookOffset{};
    // Area の通常長との差。解除後は 0 へ戻す。
    float m_LockArmLengthOffset = 0.0f;
    AreaCameraSettings m_AreaSettings{};
    DirectX::SimpleMath::Vector3 m_LookAheadOffset{};
    bool m_IsFovTransition = false;
    // 前フレームに足した運鏡の量。自動追従の目標角と FOV の基準から差し引く。
    float m_ShotYawRadians = 0.0f;
    float m_ShotFieldOfViewRadians = 0.0f;
};
