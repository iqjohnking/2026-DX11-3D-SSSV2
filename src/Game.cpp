#include "Game.h"

#include <chrono>

#include "DebugManager.h"
#include "Renderer.h"
#include "InputManager.h"
#include "SceneManager.h"

std::shared_ptr<Game> Game::GetInstance()
{
    static std::shared_ptr<Game> instance(new Game());
    return instance;
}

Game::Game() : m_Renderer(Renderer::GetInstance()), m_DebugManager(DebugManager::GetInstance()),
    m_InputManager(InputManager::GetInstance()), m_SceneManager(SceneManager::GetInstance())
{
}

HRESULT Game::Initialize(HWND window, UINT width, UINT height)
{
    const HRESULT result = m_Renderer->Initialize(window, width, height);
    if (FAILED(result))
        return result;
    const HRESULT inputResult = m_InputManager->Initialize();
    if (FAILED(inputResult))
        return inputResult;
    m_InputManager->SetActive(GetForegroundWindow() == window);
    if (!m_DebugManager->Initialize(window, m_Renderer->GetDevice(), m_Renderer->GetContext()))
        return E_FAIL;
    m_SceneManager->ChangeScene(SceneName::TITLE);
    m_SceneManager->ApplyPendingScene();
    return S_OK;
}

void Game::Update(float deltaTime)
{
    const auto start = std::chrono::steady_clock::now();
    m_FrameSeconds = deltaTime;
    m_InputManager->Update();
    if (m_InputManager->IsKeyPressed(VK_F3))
        m_DebugManager->TogglePerformance();
    m_SceneManager->ApplyPendingScene();
    // 押したフレームだけ予約し、長押しでは連続して場面を切り替えない。
    if (m_InputManager->IsKeyPressed('0'))
        m_SceneManager->ChangeToNextScene();
    if (SceneBase* scene = m_SceneManager->GetCurrentScene())
    {
        auto& objects = scene->GetGameObjectCollection();
        objects.BeginFrame();
        scene->Update(deltaTime);
        objects.Update(deltaTime);
        scene->GetCollisionSystem().Update();
        objects.EndFrame();
    }
    m_DebugManager->BeginFrame();
    m_UpdateMilliseconds = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
}

HRESULT Game::Draw()
{
    const auto start = std::chrono::steady_clock::now();
    const HRESULT drawResult = m_Renderer->Draw();
    if (FAILED(drawResult))
        return drawResult;
    if (SceneBase* scene = m_SceneManager->GetCurrentScene())
    {
        scene->Draw();
        scene->GetGameObjectCollection().Draw();
        scene->GetGameObjectCollection().EndFrame();
    }
    const SceneBase* scene = m_SceneManager->GetCurrentScene();
    m_DebugManager->Draw(m_Renderer->GetWidth(), m_Renderer->GetHeight(), m_Renderer->GetAdapterName(),
        scene ? GetSceneNameText(scene->GetName()) : "NONE");
    const auto presentStart = std::chrono::steady_clock::now();
    const HRESULT result = m_Renderer->Present();
    const auto finish = std::chrono::steady_clock::now();
    // CPU の描画時間と Present の待機時間を分けて記録する。
    m_DebugManager->SetPerformance({ m_FrameSeconds, m_UpdateMilliseconds,
        std::chrono::duration<float, std::milli>(presentStart - start).count(),
        std::chrono::duration<float, std::milli>(finish - presentStart).count() });
    return result;
}

HRESULT Game::Resize(UINT width, UINT height)
{
    return m_Renderer->Resize(width, height);
}

void Game::Shutdown()
{
    m_SceneManager->Shutdown();
    m_DebugManager->Shutdown();
    m_InputManager->Shutdown();
    m_Renderer->Shutdown();
}
