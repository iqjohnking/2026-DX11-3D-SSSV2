#pragma once

#include <Windows.h>
#include <memory>
#include <string>
#include "Audio/AudioSource.h"
#include "Core/Preferences/PlayerPreferencesController.h"
#include "UI/UiTextData.h"
#include "UI/Elements/GamepadIcons.h"
#include "UI/Elements/SpriteUI.h"
#include "Graphics/Passes/Shadow/ShadowMapPass.h"
#include "Graphics/Passes/PostProcess/PostProcessPipeline.h"
#include "Graphics/Passes/FootprintMap.h"
#include "Graphics/Passes/FullscreenPass.h"
#include "Object/Bullet/BulletLibrary.h"
#include "Object/Character/CharacterBodyPush.h"
#include "Object/Character/FootprintTracker.h"
#if defined(_DEBUG)
#include "Tools/Editor/Scene/SceneEditor.h"
#endif
#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/SceneFlow/SceneFlowData.h"

class Renderer;
class PauseMenu;
#if defined(_DEBUG)
class DebugManager;
#endif
class InputManager;
class InputActions;
class SceneManager;
class ResourceManager;
class SoundManager;
class CameraManager;
class Camera;
class SceneBase;
class ObjectManager;
class CollisionSystem;
class ParticleManager;
class BulletManager;
class EnemyManager;
class GroundDecalPass;
class LoadingScreen;
struct ObjectOutlineSettings;

/// ゲームと開発用表示の更新順序、描画順序を管理する。
class Game final
{
public:
    // ===== 準備 =====
    static std::shared_ptr<Game> GetInstance();
    ~Game();
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;
    HRESULT Initialize(HWND window, UINT width, UINT height, std::string& outError);
    HRESULT SetRenderSize(int resolution);
    bool ReloadRenderingSettings(std::string& message, ObjectOutlineSettings* outOutlines = nullptr);
#if defined(_DEBUG)
    void RequestGameplayCameraSettingsReload() { m_IsGameplayCameraReloadRequested = true; }
#endif
    void SetFootprintSettings(const FootprintSettings& settings)
    {
        m_FootprintMap.SetSettings(settings);
        m_FootprintTracker.SetSettings(settings);
    }

    // ===== 開始 =====
    bool PlayBackgroundMusic(const std::string& name, std::string& error);

    // ===== 毎フレーム =====
    /// 入力、場面切替、シミュレーションをこの順に進める。realDeltaTime は停止やスローを掛ける前の秒数。
    void Update(float realDeltaTime, std::string& outSceneLoadError);
    /// 現在の場面を描き、後処理と UI を重ねて画面へ表示する。
    HRESULT Draw();

    // ===== 終了 =====
    void Shutdown();

    // ===== 細部 =====
    HRESULT Resize(UINT width, UINT height);
    bool HasOutputTarget() const;
    bool IsMouseLookActive() const;
    /// ポーズメニューの設定で HUD の表示が許可されていれば true。メニューがなければ表示する。
    bool IsHudVisible() const;
#if defined(_DEBUG)
    bool IsToolUIVisible() const;
#endif
    bool IsPaused() const;
    void RequestExit() { m_IsExitRequested = true; }
    /// 終了要求を返してクリアする。Application が更新後、描画前に呼ぶ。
    bool ConsumeExitRequest();
    /// プレイヤー設定の正本。Application はウィンドウの切替、開発用画面は表示設定の変更にも使う。
    PlayerPreferencesController& GetPreferences() { return m_Preferences; }
    const PlayerPreferencesController& GetPreferences() const { return m_Preferences; }
    const UiTextData& GetUiTexts() const { return m_UiTexts; }
    GamepadIcons& GetGamepadIcons() { return m_GamepadIcons; }
    const SceneFlowData& GetSceneFlowData() const { return m_SceneFlowData; }
#if defined(_DEBUG)
    const std::string& GetGameplayCameraSettingsMessage() const { return m_GameplayCameraSettingsMessage; }
#endif
    ObjectManager& GetObjectManager() { return *m_ObjectManager; }
    const ObjectManager& GetObjectManager() const { return *m_ObjectManager; }
    std::shared_ptr<ParticleManager> GetParticleManager() const { return m_ParticleManager; }
    BulletLibrary& GetBulletLibrary() { return m_BulletLibrary; }
    /// 弾と敵の管理。場面の切り替えで作り直すため、場面をまたいで参照を保持しない。
    BulletManager& GetBullets() { return *m_Bullets; }
    EnemyManager& GetEnemies() { return *m_Enemies; }
    ShadowMapPass& GetShadowMapPass() { return m_ShadowMapPass; }
    const FootprintSettings& GetFootprintSettings() const { return m_FootprintMap.GetSettings(); }
#if defined(_DEBUG)
    const FootprintMap& GetFootprintMap() const { return m_FootprintMap; }
#endif
    ToneMappingPass& GetToneMappingPass() { return m_PostProcess.GetToneMappingPass(); }
    PostProcessPipeline& GetPostProcessPipeline() { return m_PostProcess; }
    SceneDefinitionApplier& GetSceneDefinitionApplier() { return m_SceneDefinitionApplier; }
    const SceneDefinitionApplier& GetSceneDefinitionApplier() const { return m_SceneDefinitionApplier; }
    CollisionSystem& GetCollisionSystem() { return *m_CollisionSystem; }
    const CollisionSystem& GetCollisionSystem() const { return *m_CollisionSystem; }

private:
    friend class SceneManager;
    // このフレームの操作先。会話の制御は会話システムの実装時に追加する。
    enum class ControlMode
    {
        Gameplay, PauseMenu, Photo, Presentation,
#if defined(_DEBUG)
        Editor,
#endif
    };

    // ===== 準備 =====
    Game();
    bool ReloadGameplayCameraSettings(std::string& message);
    bool ApplyPlayerPreferences(const PlayerPreferencesData& preferences);

    // ===== 終了 =====
    void ClearWorld();

    // ===== 細部 =====
    // Update から呼ぶ順。
    void UpdateInput(float realDeltaTime);
    // 前フレームの場面切替予約を適用し、読み込み中なら true を返す。
    bool UpdateSceneLoading(float realDeltaTime, bool& outIsSceneChanged, std::string& outSceneLoadError);
    void SelectInputMode(const SceneBase* scene, bool isGameplayActive);
#if defined(_DEBUG)
    void UpdateSceneEditor(const SceneBase* scene, bool isLoading, bool isGameplayActive);
#endif
    // メニューがこのフレームを使った(開く・操作する)場合に true を返し、世界を進めない。
    bool UpdatePauseMenu(float realDeltaTime);
#if defined(_DEBUG)
    // 編集モードの切替を反映し、編集中なら Editor を返す。
    ControlMode UpdateEditorMode(ControlMode controlMode);
#endif
    void UpdateWorld(SceneBase* scene, ControlMode controlMode, bool isGameplayActive, bool isHitStopFrame, float realDeltaTime);
    // 主役へこのフレームの操作可否とカメラを渡し、世界の時間倍率を返す。
    float PreparePlayer(ControlMode controlMode, bool isGameplayActive, bool isHitStopFrame);
#if defined(_DEBUG)
    /// 更新後の状態でツールバーを描き、編集モードの切り替えや配置操作の要求を反映する。
    void DrawToolLayout(ControlMode controlMode);
#endif
    // Draw から呼ぶ順。
    // 3D 世界を HDR へ描き、後処理まで行う。
    HRESULT DrawWorld(SceneBase& scene, const Camera& camera);
    void DrawWorldOverlayAndUI(SceneBase& scene, const Camera& camera);
#if defined(_DEBUG)
    void DrawTools(const SceneBase* scene, const Camera& camera, bool isLoading);
#endif

    std::unique_ptr<PauseMenu> m_PauseMenu;
    std::unique_ptr<LoadingScreen> m_LoadingScreen;
    // 場面を切り替える時の暗転。HUD と読み込み画面の上、開発ツールの下に重ねる。
    SpriteUI m_TransitionFade;
    GamepadIcons m_GamepadIcons;
    SceneFlowData m_SceneFlowData;
    UiTextData m_UiTexts;
    bool m_IsExitRequested = false;
    // 適用関数が this を捕捉するため、Game のメンバーとして同じ寿命で持つ。
    PlayerPreferencesController m_Preferences;
    std::shared_ptr<Renderer> m_Renderer;
#if defined(_DEBUG)
    std::shared_ptr<DebugManager> m_DebugManager;
#endif
    std::shared_ptr<InputManager> m_InputManager;
    std::shared_ptr<InputActions> m_InputActions;
    std::shared_ptr<SceneManager> m_SceneManager;
    bool m_IsSceneClockResetRequested = false;
    std::shared_ptr<ResourceManager> m_ResourceManager;
    std::shared_ptr<SoundManager> m_SoundManager;
    AudioSource m_BackgroundMusic;
    std::shared_ptr<CameraManager> m_CameraManager;
    // 現在の世界を保持する。以下の三つは場面の切り替えで管理者を残し、内容だけを解放する。
    std::shared_ptr<ObjectManager> m_ObjectManager;
    std::shared_ptr<CollisionSystem> m_CollisionSystem;
    std::shared_ptr<ParticleManager> m_ParticleManager;
    // 重なったキャラクター同士の押し戻し。衝突の通知が終わってから解く。
    CharacterBodyPush m_CharacterBodyPush;
    // 弾の種類は全ての場面で共有する。弾の管理より後に解放されるよう先に置く。
    BulletLibrary m_BulletLibrary;
    // 弾と敵の管理は場面の切り替えで作り直す。敵は弾を参照するため、弾の後に置く。
    std::unique_ptr<BulletManager> m_Bullets;
    std::unique_ptr<EnemyManager> m_Enemies;
    std::shared_ptr<GroundDecalPass> m_GroundDecalPass;
    SceneDefinitionApplier m_SceneDefinitionApplier;
    // Debug ビルドだけ、ステージの編集状態を保持する。
#if defined(_DEBUG)
    SceneEditor m_SceneEditor;
    std::string m_GameplayCameraSettingsMessage;
    bool m_IsGameplayCameraReloadRequested = false;
#endif
    ShadowMapPass m_ShadowMapPass;
    PostProcessPipeline m_PostProcess;
    FullscreenPass m_DisplayPass;
    // 地面にいる角色の足跡。Tracker が凹みを押し、Map が画像に覚えて地形の shader へ渡す。
    FootprintMap m_FootprintMap;
    FootprintTracker m_FootprintTracker;
#if defined(_DEBUG)
    float m_FrameSeconds = 0.0f;
    float m_UpdateMilliseconds = 0.0f;
#endif
};
