#pragma once

#include <memory>
#include <optional>
#include "Camera/Camera.h"
#include "Camera/FreeCameraController.h"
#include "Camera/AreaCameraSettings.h"
#include "Collision/AttackSettings.h"
#include "Camera/CameraPreferences.h"
#include "Camera/CameraShotPlayer.h"

class ObjectManager;
class PlayableCharacterBase;
struct VictoryCameraSettings;

/// カメラと制御を所有し、Game が入力処理と更新の順序を決める。
class CameraManager final
{
public:
    /// 共通のカメラ管理インスタンスを取得する。
    static std::shared_ptr<CameraManager> GetInstance();
    CameraManager(const CameraManager&) = delete;
    CameraManager& operator=(const CameraManager&) = delete;

    Camera& GetCamera() { return m_Camera; }
    const Camera& GetCamera() const { return m_Camera; }
    /// 描画用のカメラを値で返す。被弾の揺れはこの写しだけに加える。
    Camera GetRenderCamera() const;
    CameraControllerBase* GetCameraController() const { return m_CameraController.get(); }
    bool IsMouseLookEnabled() const { return IsGameplayCameraActive(); }
    /// ゲームプレイ中に視線基準の移動が無効なら、描画用の注視点補正を含まない Arm の水平角を返す。
    std::optional<float> GetGameplayMovementYaw() const;
    /// カメラ・追従先・現在のモード・Area 設定を初期化する。共用のゲームプレイ設定と操作の好みは保つ。
    void Reset();
    /// プレイヤーを追従するゲームプレイ用カメラを設定する。
    void ConfigureGameplay(
        const ObjectManager& objects,
        std::weak_ptr<PlayableCharacterBase> player);
#if defined(_DEBUG)
    /// Game が決めた開発モードに合わせて制御を切り替える。
    bool SetEditorCameraEnabled(bool isEnabled);
    bool IsEditorCameraActive() const { return m_SavedEditorCamera.has_value(); }
#endif
    bool IsGameplayCameraActive() const;
    bool ApplyAreaCameraSettings(const AreaCameraSettings& settings);
    bool IsAreaCameraMovementBasisChanged(const AreaCameraSettings& settings) const;
    /// 演出側がカメラを操作している間を除き、現在のコントローラーで視点を更新する。
    void Update(float deltaTime);
    void SetGameplayCameraSettings(const GameplayCameraSettings& settings);
    const GameplayCameraSettings& GetGameplayCameraSettings() const { return m_GameplayCameraSettings; }
    void RequestShake(HitStrength strength);
    void ClearHitShake();
    /// 動作の運鏡を始める。計時はゲーム時間で、Game が UpdateShots で進める。
    void StartShot(const CameraShotSettings& shot, bool isHeldThroughRun = false) { m_Shots.StartShot(shot, isHeldThroughRun); }
    /// 運鏡をゲーム時間で進める。ヒットストップ中に止まるよう、実時間の Update とは分けている。
    void UpdateShots(float gameDeltaTime) { m_Shots.UpdateShots(gameDeltaTime); }
    void ReleaseShots(CameraShotPlayer::ShotRelease release) { m_Shots.ReleaseShots(release); }
    /// ゲームプレイ用カメラと主役の間を遮る物体を、設定に従って透過させる。視線がない場合は元の不透明度へ戻す。
    void UpdateOcclusion(float deltaTime);
    void SetCameraPreferences(const CameraPreferences& preferences);
    /// 現在のカメラを保存して写真モードへ入る。設定が無効か、開発用カメラを操作中なら false。
    bool BeginPhotoMode(const FreeCameraControllerSettings& settings);
    void UpdatePhotoMode(float deltaTime);
    /// 写真モードを抜け、開始前のカメラを復元する。
    void EndPhotoMode();
    bool IsPhotoModeActive() const { return m_SavedPhotoCamera.has_value(); }

    /// 通常の追従を一時停止して演出前のカメラを保存する。通常の追従中でなければ false。
    bool BeginCutscene();
    /// 演出前のカメラを復元し、通常の追従更新を再開する。
    void EndCutscene();
    /// プレイヤーのワールド姿勢を基準に、現在の構図から勝利の構図へ移る。
    bool BeginVictory(const DirectX::SimpleMath::Matrix& playerWorld, const VictoryCameraSettings& settings);
    /// 勝利演出の開始が途中で失敗したとき、遊び用の追従へ戻す。
    void CancelVictory();
    /// 勝利カメラを最後の構図まで進める。演出を飛ばした時に使う。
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
    CameraShotPlayer m_Shots;
    // 通常制御の状態を残したまま、同じ Camera の表示だけ一時的に変更する。
    std::optional<Camera> m_SavedPhotoCamera;
    std::optional<Camera> m_SavedCutsceneCamera;
    FreeCameraController m_PhotoController;
    CameraPreferences m_Preferences;
    std::unique_ptr<CameraControllerBase> m_CameraController;
    const ObjectManager* m_Objects = nullptr;
    std::weak_ptr<PlayableCharacterBase> m_Player;
    AreaCameraSettings m_AreaCameraSettings{};
#if defined(_DEBUG)
    std::optional<Camera> m_SavedEditorCamera;
    std::unique_ptr<CameraControllerBase> m_SavedEditorController;
    FreeCameraControllerSettings m_FreeCameraSettings{};
#endif
};
