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
class PlayableCharacterBase;
struct VictoryCameraSettings;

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
    bool SetEditorCameraEnabled(bool isEnabled);
    bool IsEditorCameraActive() const { return m_SavedEditorCamera.has_value(); }
#endif
    bool IsGameplayCameraActive() const;
    bool ApplyAreaCameraSettings(const AreaCameraSettings& settings);
    bool IsAreaCameraMovementBasisChanged(const AreaCameraSettings& settings) const;
    // 現在の制御に従ってカメラの視点を更新する。
    void Update(float deltaTime);
    void SetGameplayCameraSettings(const GameplayCameraSettings& settings);
    const GameplayCameraSettings& GetGameplayCameraSettings() const { return m_GameplayCameraSettings; }
    void RequestShake(HitStrength strength);
    void ClearHitShake();
    // プレイヤーを遮る物体を、各物体の設定に従って淡化・復帰させる。
    void UpdateOcclusion(float deltaTime);
    void SetPlayerPreferences(const PlayerPreferencesData& preferences);
    bool BeginPhotoMode(const FreeCameraControllerSettings& settings);
    void UpdatePhotoMode(float deltaTime);
    void EndPhotoMode();
    bool IsPhotoModeActive() const { return m_SavedPhotoCamera.has_value(); }

    bool BeginCutscene();
    void EndCutscene();
    bool BeginVictory(const DirectX::SimpleMath::Matrix& playerWorld, const VictoryCameraSettings& settings);
    // 勝利演出の開始が途中で失敗したとき、遊び用の追従へ戻す。
    void CancelVictory();
    // 勝利カメラを最後の構図まで進める。演出を飛ばした時に使う。
    void FinishVictory();
    bool IsVictoryCameraActive() const;
    bool IsVictoryFinished() const;

private:
    CameraManager() = default;
    // 現在の設定を引き継ぎ、ゲーム用コントローラーを作る。
    bool SelectCameraController();
    const CameraShakeSettings::Profile& GetHitShakeProfile(HitStrength strength) const;

    Camera m_Camera;
    GameplayCameraSettings m_GameplayCameraSettings{};
    HitStrength m_ActiveHitShake = HitStrength::None;
    HitStrength m_PendingHitShake = HitStrength::None;
    float m_HitShakeElapsedSeconds = 0.0f;
    // 通常制御の状態を残したまま、同じ Camera の表示だけ一時的に変更する。
    std::optional<Camera> m_SavedPhotoCamera;
    std::optional<Camera> m_SavedCutsceneCamera;
    FreeCameraController m_PhotoController;
    PlayerPreferencesData m_PlayerPreferences;
    std::unique_ptr<CameraControllerBase> m_CameraController;
    const ObjectManager* m_Objects = nullptr;
    const CollisionSystem* m_Collision = nullptr;
    std::weak_ptr<PlayableCharacterBase> m_Player;
    AreaCameraSettings m_AreaCameraSettings{};
#if defined(_DEBUG)
    std::optional<Camera> m_SavedEditorCamera;
    std::unique_ptr<CameraControllerBase> m_SavedEditorController;
    FreeCameraControllerSettings m_FreeCameraSettings{};
#endif
};
