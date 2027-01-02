#pragma once

class CharacterBase;

#include <memory>
#include <optional>
#include <string_view>
#include "Camera/Camera.h"
#include "Camera/FreeCameraController.h"
#include "Camera/AreaCameraSettings.h"
#include "Collision/AttackSettings.h"
#include "Camera/CameraPreferences.h"
#include "Camera/CameraShotPlayer.h"
#include "Camera/CameraShotSettingsLoader.h"

class GameplayCameraController;
class ObjectManager;
class PlayableCharacterBase;

/// カメラと制御を所有し、Game が入力処理と更新の順序を決める。
/// 編集（F1）・写真モード・演出は、通常の追従を残したまま表示用の Camera だけを借りて動かし、抜ける時に入る前の視点へ戻す。
class CameraManager final
{
public:
    /// 共通のカメラ管理インスタンスを取得する。
    static std::shared_ptr<CameraManager> GetInstance();
    CameraManager(const CameraManager&) = delete;
    CameraManager& operator=(const CameraManager&) = delete;
    ~CameraManager();

    Camera& GetCamera() { return m_Camera; }
    const Camera& GetCamera() const { return m_Camera; }
    /// 描画用のカメラを値で返す。被弾の揺れはこの写しだけに加える。
    Camera GetRenderCamera() const;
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
    /// Game が決めた開発モードに合わせて、編集用の自由カメラへ切り替える。演出か写真モードの間は切り替えず false。
    bool SetEditorCameraEnabled(bool isEnabled);
    bool IsEditorCameraActive() const { return m_SavedEditorCamera.has_value(); }
    /// 編集用の自由カメラ。編集中でなければ nullptr。
    FreeCameraController* GetEditorCameraController() { return IsEditorCameraActive() ? &m_EditorController : nullptr; }
#endif
    bool IsGameplayCameraActive() const;
    bool ApplyAreaCameraSettings(const AreaCameraSettings& settings);
    bool IsAreaCameraMovementBasisChanged(const AreaCameraSettings& settings) const;
    /// 演出側がカメラを操作している間を除き、現在のコントローラーで視点を更新する。
    void Update(float deltaTime);
    const CameraShotPresets& GetShotPresets() const { return m_ShotPresets; }
    void SetShotPresets(const CameraShotPresets& presets) { m_ShotPresets = presets; }
    void SetGameplayCameraSettings(const GameplayCameraSettings& settings);
    const GameplayCameraSettings& GetGameplayCameraSettings() const { return m_GameplayCameraSettings; }
    void RequestShake(HitStrength strength);
    void ClearHitShake();
    /// 注視点を保ったまま、seconds（実時間）かけて視野角を fieldOfViewScale 倍へ狭め、同じ大きさに映るよう引く。
    /// 終わった後もその構図を保ち、Reset で戻す。描画用の写しだけに掛ける。
    void StartDollyZoom(float seconds, float fieldOfViewScale);
    /// worldDirection を画面へ写した向きに沿って、seconds（実時間）かけて往復しながら弱まる揺れ。被弾の揺れは止める。演出中も使える。
    void StartDirectionalShake(const DirectX::SimpleMath::Vector3& worldDirection, float amplitudeDegrees, float seconds, float cycles);
    /// 動作の運鏡を始める。Game が UpdateShots で進める。
    /// 主役の運鏡が相手の方向を向くもの（TargetAxis）なら、その裏で追従カメラも相手と主役が一緒に映る角度へ回し、終わりをそこへつなぐ。
    void StartShot(const CameraShotSettings& shot, bool isHeldThroughRun = false, const CharacterBase* owner = nullptr,
        std::optional<DirectX::SimpleMath::Vector3> focusTarget = std::nullopt);
    void StartShotByName(std::string_view name, const CharacterBase* owner = nullptr, bool canHoldThroughRun = false,
        std::optional<DirectX::SimpleMath::Vector3> focusTarget = std::nullopt);
    /// ヒットストップ中はどちらの時計も止める。
    void UpdateShots(float gameDeltaTime, float realDeltaTime) { m_Shots.UpdateShots(gameDeltaTime, realDeltaTime); }
    void ReleaseShots(CameraShotPlayer::ShotRelease release, const CharacterBase* owner = nullptr) { m_Shots.ReleaseShots(release, owner); }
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
    CameraManager();
    // 現在の設定を引き継ぎ、通常の追従を作る。
    bool CreateGameplayController();
    const CameraShakeSettings::Profile& GetHitShakeProfile(HitStrength strength) const;
    void AdvanceDirectionalShake(float deltaTime);
    // 主役の背後の水平角 yaw から、target と主役の足元が一緒に映る俯角を求める。今の俯角から浅くしていき、映らなければ std::nullopt。
    // 追従カメラの写しで試すので、今の視点は変わらない。base は視野角などの元になるカメラ。
    std::optional<float> FindFramingPitch(const Camera& base, float yaw, const DirectX::SimpleMath::Vector3& target) const;
    // 追従カメラを、主役の背後から target を見る角度へ回し始める。
    void TurnGameplayCamera(const DirectX::SimpleMath::Vector3& target, float seconds);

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
    CameraShotPresets m_ShotPresets;
    CameraShotPlayer m_Shots;
    // 値がある間は、その用途が m_Camera を動かしている。中身は入る前の視点。
    std::optional<Camera> m_SavedPhotoCamera;
    std::optional<Camera> m_SavedCutsceneCamera;
    FreeCameraController m_PhotoController;
    CameraPreferences m_Preferences;
    // 通常の追従。他の用途が m_Camera を動かしている間も残す。
    std::unique_ptr<GameplayCameraController> m_GameplayController;
    const ObjectManager* m_Objects = nullptr;
    std::weak_ptr<PlayableCharacterBase> m_Player;
    AreaCameraSettings m_AreaCameraSettings{};
#if defined(_DEBUG)
    std::optional<Camera> m_SavedEditorCamera;
    FreeCameraController m_EditorController;
#endif
};
