#pragma once

#include <Windows.h>
#include <memory>
#include <string>
#include "Audio/AudioSource.h"
#include "Core/Preferences/PlayerPreferences.h"
#include "UI/UiTextData.h"
#include "UI/Elements/GamepadIcons.h"
#include "Graphics/Passes/Shadow/ShadowMapPass.h"
#include "Graphics/Passes/PostProcess/PostProcessPipeline.h"
#include "Graphics/Passes/FootprintMap.h"
#include "Graphics/Passes/FullscreenPass.h"
#include "Object/Character/FootprintTracker.h"
#if defined(_DEBUG)
#include "Tools/Editor/Scene/SceneEditor.h"
#endif
#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/Flow/SceneFlowData.h"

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
class ObjectManager;
class CollisionSystem;
class ParticleManager;
class BulletManager;
class LoadingScreen;
struct ObjectOutlineSettings;

// ゲームと開発用表示の更新順序、描画順序を管理する。
class Game final
{
public:
    static std::shared_ptr<Game> GetInstance();
    ~Game();
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    HRESULT Initialize(HWND window, UINT width, UINT height, std::string& outError);
    void Update(float realDeltaTime, std::string& outSceneLoadError);
    HRESULT Draw();
    HRESULT Resize(UINT width, UINT height);
    bool HasOutputTarget() const;
    void Shutdown();
    bool IsMouseLookActive() const;
    bool IsPaused() const;
    void RequestExit() { m_IsExitRequested = true; }
    bool ConsumeExitRequest();
    const PlayerPreferencesData& GetPlayerPreferences() const { return m_PlayerPreferences; }
    const PlayerPreferencesData& GetPendingDisplaySettings() const { return m_PendingDisplaySettings; }
    bool HasPendingDisplaySettings() const { return m_HasPendingDisplaySettings; }
    void RequestDisplaySettings(const PlayerPreferencesData& preferences);
    bool CompleteDisplaySettings(bool isApplied);
    // 拒否した表示設定を元に戻せなかった時、実際の画面状態を偏好へ記録して知らせる。
    void RecordDisplayRestoreFailure(int windowMode, int resolution);
    int GetMaxResolution() const;
    HRESULT SetRenderSize(int resolution);
    const std::string& GetDisplaySettingsMessage() const { return m_DisplaySettingsMessage; }
    int GetFrameLimit() const { return m_PlayerPreferences.FrameLimit; }
#if defined(_DEBUG)
    bool IsToolUIVisible() const;
    void SetFrameLimit(int limit);
#endif
    const UiTextData& GetUiTexts() const { return m_UiTexts; }
    GamepadIcons& GetGamepadIcons() { return m_GamepadIcons; }
    const SceneFlowData& GetSceneFlowData() const { return m_SceneFlowData; }
    bool PlayBackgroundMusic(const std::string& name, std::string& error);
    bool ReloadRenderingSettings(std::string& message, ObjectOutlineSettings* outOutlines = nullptr);
#if defined(_DEBUG)
    void RequestGameplayCameraSettingsReload() { m_IsGameplayCameraReloadRequested = true; }
    const std::string& GetGameplayCameraSettingsMessage() const { return m_GameplayCameraSettingsMessage; }
#endif
    ObjectManager& GetObjectManager() { return *m_ObjectManager; }
    const ObjectManager& GetObjectManager() const { return *m_ObjectManager; }
    std::shared_ptr<ParticleManager> GetParticleManager() const { return m_ParticleManager; }
    BulletManager& GetBulletManager() { return *m_BulletManager; }
    ShadowMapPass& GetShadowMapPass() { return m_ShadowMapPass; }
    const FootprintSettings& GetFootprintSettings() const { return m_FootprintMap.GetSettings(); }
    void SetFootprintSettings(const FootprintSettings& settings)
    {
        m_FootprintMap.SetSettings(settings);
        m_FootprintTracker.SetSettings(settings);
    }
    ToneMappingPass& GetToneMappingPass() { return m_PostProcess.GetToneMappingPass(); }
    PostProcessPipeline& GetPostProcessPipeline() { return m_PostProcess; }
    SceneDefinitionApplier& GetSceneDefinitionApplier() { return m_SceneDefinitionApplier; }
    const SceneDefinitionApplier& GetSceneDefinitionApplier() const { return m_SceneDefinitionApplier; }
    CollisionSystem& GetCollisionSystem() { return *m_CollisionSystem; }
    const CollisionSystem& GetCollisionSystem() const { return *m_CollisionSystem; }

private:
    friend class SceneManager;
    Game();
    // このフレームの操作先。会話の制御は会話システムの実装時に追加する。
    enum class ControlMode
    {
        Gameplay, PauseMenu, Photo, Presentation,
#if defined(_DEBUG)
        Editor,
#endif
    };
    void ClearWorld();
    bool ReloadGameplayCameraSettings(std::string& message);
    bool ApplyPlayerPreferences(const PlayerPreferencesData& preferences);
    // メニューがこのフレームを使った(開く・操作する)場合に true を返し、世界を進めない。
    bool UpdatePauseMenu();
    // メニューを閉じたときなど、変更済みのプレイヤー設定をまとめて保存する。
    void SavePreferencesIfDirty();
    std::unique_ptr<PauseMenu> m_PauseMenu;
    std::unique_ptr<LoadingScreen> m_LoadingScreen;
    GamepadIcons m_GamepadIcons;
    SceneFlowData m_SceneFlowData;
    UiTextData m_UiTexts;
    bool m_IsExitRequested = false;
    // プレイヤー設定の正本。メニューは変更を要求するだけで、採否は Game が決める。
    PlayerPreferencesData m_PlayerPreferences;
    PlayerPreferencesData m_PendingDisplaySettings;
    HWND m_Window = nullptr;
    bool m_HasPendingDisplaySettings = false;
    std::string m_DisplaySettingsMessage;
    bool m_IsPreferencesDirty = false;
    std::shared_ptr<Renderer> m_Renderer;
#if defined(_DEBUG)
    std::shared_ptr<DebugManager> m_DebugManager;
#endif
    std::shared_ptr<InputManager> m_InputManager;
    std::shared_ptr<InputActions> m_InputActions;
    std::shared_ptr<SceneManager> m_SceneManager;
    std::shared_ptr<ResourceManager> m_ResourceManager;
    std::shared_ptr<SoundManager> m_SoundManager;
    AudioSource m_BackgroundMusic;
    std::shared_ptr<CameraManager> m_CameraManager;
    // 現在の世界を保持する。場面の切り替えでは管理者を残し、内容だけを解放する。
    std::shared_ptr<ObjectManager> m_ObjectManager;
    std::shared_ptr<CollisionSystem> m_CollisionSystem;
    std::shared_ptr<ParticleManager> m_ParticleManager;
    std::shared_ptr<BulletManager> m_BulletManager;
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
