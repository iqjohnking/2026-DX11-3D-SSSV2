#pragma once

#include <memory>
#include <optional>
#include "Camera/Camera.h"
#include "Camera/FreeCameraController.h"
#include "Camera/AreaCameraSettings.h"
#include "Collision/AttackSettings.h"
#include "Core/Preferences/PlayerPreferences.h"

class ObjectManager;
class CollisionSystem;
class CharacterBase;
class PlayableCharacterBase;
struct VictoryCameraSettings;
struct HitInfo;

// カメラと制御を所有し、Game が入力処理と更新の順序を決める。
class CameraManager final
{
public:
    // 共通のカメラ管理インスタンスを取得する。
    static std::shared_ptr<CameraManager> GetInstance();
    CameraManager(const CameraManager&) = delete;
    CameraManager& operator=(const CameraManager&) = delete;

    Camera& GetCamera() { return m_Camera; }
    const Camera& GetCamera() const { return m_Camera; }
    Camera GetRenderCamera() const;
    Camera* GetCurrentCamera() { return &m_Camera; }
    const Camera* GetCurrentCamera() const { return &m_Camera; }
    CameraControllerBase* GetCameraController() const { return m_CameraController.get(); }
    bool IsMouseLookEnabled() const { return IsGameplayCameraActive(); }
    // 描画用 LookAt の補正を含まない、Arm の水平角度を移動へ渡す。
    std::optional<float> GetGameplayMovementYaw() const;
    // カメラ・追従先・各モードの設定を初期状態に戻す。
    void Reset();
    // プレイヤーを追従するゲームプレイ用カメラを設定する。
    void ConfigureGameplay(
        const ObjectManager& objects,
        const CollisionSystem& collision,
        std::weak_ptr<PlayableCharacterBase> player);
#if defined(_DEBUG)
    // Game が決めた開発モードに合わせて制御を切り替える。
    bool SetDebugFreeCameraEnabled(bool isEnabled);
#endif
    bool IsGameplayCameraActive() const { return m_Objects && !m_IsFreeCameraMode && !IsVictoryCameraActive(); }
    bool BeginVictory(const DirectX::SimpleMath::Matrix& playerWorld, const VictoryCameraSettings& settings);
    bool IsVictoryCameraActive() const;
    bool IsVictoryFinished() const;
    bool ApplyAreaCameraSettings(const AreaCameraSettings& settings);
    // 現在の制御に従ってカメラの視点を更新する。
    void Update(float deltaTime);
    void SetHitShakeSettings(const CameraShakeSettings& settings);
    void RequestHitShake(const CharacterBase& target, const HitInfo& hit);
    void ClearHitShake();
    // プレイヤーを遮る物体を、各物体の設定に従って淡化・復帰させる。
    void UpdateOcclusion(float opacity, float fadeRatePerSecond, float restoreRatePerSecond, float deltaTime);
    void SetPlayerPreferences(const PlayerPreferencesData& preferences);
    bool BeginPhotoMode(const FreeCameraControllerSettings& settings);
    void UpdatePhotoMode(float deltaTime);
    void EndPhotoMode();
    bool IsPhotoModeActive() const { return m_SavedPhotoCamera.has_value(); }

private:
    CameraManager() = default;
    // 調整値を引き継ぎ、自由カメラまたは第三者視点の制御に切り替える。
    bool SelectCameraController();
    const CameraShakeSettings::Profile& GetHitShakeProfile(HitStrength strength) const;

    Camera m_Camera;
    CameraShakeSettings m_HitShakeSettings{};
    HitStrength m_ActiveHitShake = HitStrength::None;
    HitStrength m_PendingHitShake = HitStrength::None;
    float m_HitShakeElapsedSeconds = 0.0f;
    // 通常制御の状態を残したまま、同じ Camera の表示だけ一時的に変更する。
    std::optional<Camera> m_SavedPhotoCamera;
    FreeCameraController m_PhotoController;
    PlayerPreferencesData m_PlayerPreferences;
    std::unique_ptr<CameraControllerBase> m_CameraController;
    const ObjectManager* m_Objects = nullptr;
    const CollisionSystem* m_Collision = nullptr;
    std::weak_ptr<PlayableCharacterBase> m_Player;
    bool m_IsFreeCameraMode = false;
    AreaCameraSettings m_AreaCameraSettings{};
    FreeCameraControllerSettings m_FreeCameraSettings{};
};
