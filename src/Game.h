#pragma once

#include <Windows.h>
#include <memory>

class Renderer;
class DebugManager;
class InputManager;
class SceneManager;
class ResourceManager;
class SoundManager;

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

private:
    Game();
    std::shared_ptr<Renderer> m_Renderer;
    std::shared_ptr<DebugManager> m_DebugManager;
    std::shared_ptr<InputManager> m_InputManager;
    std::shared_ptr<SceneManager> m_SceneManager;
    std::shared_ptr<ResourceManager> m_ResourceManager;
    std::shared_ptr<SoundManager> m_SoundManager;
    float m_FrameSeconds = 0.0f;
    float m_UpdateMilliseconds = 0.0f;
};
