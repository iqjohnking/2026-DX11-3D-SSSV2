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
    /// 注視点を保ったまま、seconds（実時間）かけて視野角を fieldOfViewScale 倍へ狭め、同じ大きさに映るよう引く。
    /// 終わった後もその構図を保ち、Reset で戻す。描画用の写しだけに掛ける。
    void StartDollyZoom(float seconds, float fieldOfViewScale);
    /// worldDirection を画面へ写した向きに沿って、seconds（実時間）かけて往復しながら弱まる揺れ。被弾の揺れは止める。演出中も使える。
    void StartDirectionalShake(const DirectX::SimpleMath::Vector3& worldDirection, float amplitudeDegrees, float seconds, float cycles);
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
    /// 視野角と傾きを演出前へ戻し、演出が最後に見ていた物と主役が一緒に映る位置（無理なら演出前の角度）へ置いて、
    /// 通常の追従を再開する。置き方は PlaceGameplayCamera と同じ。
    void EndCutscene();
    /// 演出中に、演出の視点（position から target を見る）が見せていた target と主役が一緒に映るゲームプレイの視点を求める
    /// （通常の追従へ戻る構図の到達点）。主役から target への向きで主役の反対側に置き、映らなければ俯角を浅くしていく。
    /// 許される最も浅い俯角でも映らなければ、演出前の角度に戻す。映るかは target と主役の足元の 2 点で判断する。
    /// target が主役から水平に 1 未満なら、演出の視線の向きを使う。
    /// 追従カメラはこの位置に置かれた状態になる。追従カメラが無ければ std::nullopt。
    std::optional<Camera> PlaceGameplayCamera(const DirectX::SimpleMath::Vector3& position, const DirectX::SimpleMath::Vector3& target);

private:
    CameraManager() = default;
    // 現在の設定を引き継ぎ、ゲーム用コントローラーを作る。
    bool SelectCameraController();
    const CameraShakeSettings::Profile& GetHitShakeProfile(HitStrength strength) const;
    void AdvanceDirectionalShake(float deltaTime);

    Camera m_Camera;
    GameplayCameraSettings m_GameplayCameraSettings{};
    HitStrength m_ActiveHitShake = HitStrength::None;
    HitStrength m_PendingHitShake = HitStrength::None;
    float m_HitShakeElapsedSeconds = 0.0f;
    // 0 以下なら掛けない。
    float m_DollyZoomSeconds = 0.0f;
    float m_DollyZoomElapsedSeconds = 0.0f;
    float m_DollyZoomFieldOfViewScale = 1.0f;
    // 0 以下なら揺らさない。
    float m_DirectionalShakeSeconds = 0.0f;
    float m_DirectionalShakeElapsedSeconds = 0.0f;
    float m_DirectionalShakeDegrees = 0.0f;
    float m_DirectionalShakeCycles = 0.0f;
    DirectX::SimpleMath::Vector3 m_DirectionalShakeDirection{};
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
