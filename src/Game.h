#pragma once

#include <Windows.h>
#include <cstdint>
#include <memory>
#include "ShadowMapPass.h"

class Renderer;
class DebugManager;
class InputManager;
class InputActions;
class SceneManager;
class ResourceManager;
class SoundManager;
class CameraManager;
class ObjectManager;
class CollisionSystem;
class ParticleManager;

// ゲームと開発用表示の更新順序、描画順序を管理する。
class Game final
{
public:
    static std::shared_ptr<Game> GetInstance();
    ~Game() = default;
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    HRESULT Initialize(HWND window, UINT width, UINT height);
    void Update(float deltaTime);
    HRESULT Draw();
    HRESULT Resize(UINT width, UINT height);
    void Shutdown();
    bool IsMouseLookActive() const;
    ObjectManager& GetObjectManager() { return *m_ObjectManager; }
    const ObjectManager& GetObjectManager() const { return *m_ObjectManager; }
    std::shared_ptr<ParticleManager> GetParticleManager() const { return m_ParticleManager; }
    CollisionSystem& GetCollisionSystem() { return *m_CollisionSystem; }
    const CollisionSystem& GetCollisionSystem() const { return *m_CollisionSystem; }

private:
    friend class SceneManager;
    Game();
    void ClearWorld();
    std::shared_ptr<Renderer> m_Renderer;
    std::shared_ptr<DebugManager> m_DebugManager;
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
    ShadowMapPass m_ShadowMapPass;
    float m_FrameSeconds = 0.0f;
    float m_UpdateMilliseconds = 0.0f;
    std::uint64_t m_LoadedSceneSettingsRevision = 0;
};
