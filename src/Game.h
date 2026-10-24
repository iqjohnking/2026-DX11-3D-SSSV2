#pragma once

#include <Windows.h>
#include <cstdint>
#include <memory>
#include <vector>
#include "ActionHint.h"
#include "PlayerPreferences.h"
#include "ShadowMapPass.h"
#include "PostProcessPipeline.h"
#if defined(_DEBUG)
#include "SceneEditor.h"
#endif
#include "SceneDefinitionApplier.h"

class Renderer;
class PauseMenu;
class ActionHintsUI;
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

// ゲームと開発用表示の更新順序、描画順序を管理する。
class Game final
{
public:
    static std::shared_ptr<Game> GetInstance();
    ~Game();
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    HRESULT Initialize(HWND window, UINT width, UINT height);
    void Update(float deltaTime);
    HRESULT Draw();
    HRESULT Resize(UINT width, UINT height);
    void Shutdown();
    bool IsMouseLookActive() const;
    bool IsPaused() const;
    ObjectManager& GetObjectManager() { return *m_ObjectManager; }
    const ObjectManager& GetObjectManager() const { return *m_ObjectManager; }
    std::shared_ptr<ParticleManager> GetParticleManager() const { return m_ParticleManager; }
    ShadowMapPass& GetShadowMapPass() { return m_ShadowMapPass; }
    ToneMappingPass& GetToneMappingPass() { return m_PostProcess.GetToneMappingPass(); }
    PostProcessPipeline& GetPostProcessPipeline() { return m_PostProcess; }
    SceneDefinitionApplier& GetSceneDefinitionApplier() { return m_SceneDefinitionApplier; }
    const SceneDefinitionApplier& GetSceneDefinitionApplier() const { return m_SceneDefinitionApplier; }
    CollisionSystem& GetCollisionSystem() { return *m_CollisionSystem; }
    const CollisionSystem& GetCollisionSystem() const { return *m_CollisionSystem; }

private:
    friend class SceneManager;
    Game();
    void ClearWorld();
    bool ApplyPlayerPreferences(const PlayerPreferencesData& preferences);
    // メニューがこのフレームを使った(開く・操作する)場合に true を返し、世界を進めない。
    bool UpdatePauseMenu();
    // メニューを閉じたときなど、変更済みのプレイヤー設定をまとめて保存する。
    void SavePreferencesIfDirty();
    std::unique_ptr<PauseMenu> m_PauseMenu;
    std::unique_ptr<ActionHintsUI> m_ActionHintsUI;
    // 毎フレーム作り直す操作一覧。確保を使い回すためだけに持つ。
    std::vector<ActionHint> m_ActionHints;
    bool m_ActionHintsFailureReported = false;
    // プレイヤー設定の正本。メニューは変更を要求するだけで、採否は Game が決める。
    PlayerPreferencesData m_PlayerPreferences;
    bool m_PreferencesDirty = false;
    std::shared_ptr<Renderer> m_Renderer;
#if defined(_DEBUG)
    std::shared_ptr<DebugManager> m_DebugManager;
#endif
    std::shared_ptr<InputManager> m_InputManager;
    std::shared_ptr<InputActions> m_InputActions;
    std::shared_ptr<SceneManager> m_SceneManager;
    std::shared_ptr<ResourceManager> m_ResourceManager;
    std::shared_ptr<SoundManager> m_SoundManager;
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
#endif
    ShadowMapPass m_ShadowMapPass;
    PostProcessPipeline m_PostProcess;
#if defined(_DEBUG)
    float m_FrameSeconds = 0.0f;
    float m_UpdateMilliseconds = 0.0f;
#endif
};
