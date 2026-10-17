#include "Game.h"

#include <chrono>

#include "DebugManager.h"
#include "Renderer.h"
#include "InputManager.h"
#include "InputActions.h"
#include "SceneManager.h"
#include "ResourceManager.h"
#include "SoundManager.h"
#include "CameraManager.h"
#include "RenderingSettings.h"

std::shared_ptr<Game> Game::GetInstance()
{
    static std::shared_ptr<Game> instance(new Game());
    return instance;
}

Game::Game() : 
    m_Renderer(Renderer::GetInstance()), m_DebugManager(DebugManager::GetInstance()),
    m_InputManager(InputManager::GetInstance()), m_InputActions(InputActions::GetInstance()),
    m_SceneManager(SceneManager::GetInstance()),
    m_ResourceManager(ResourceManager::GetInstance()), m_SoundManager(SoundManager::GetInstance()),
    m_CameraManager(CameraManager::GetInstance()), m_ObjectManager(ObjectManager::GetInstance()),
    m_CollisionSystem(CollisionSystem::GetInstance())
{
}

HRESULT Game::Initialize(HWND window, UINT width, UINT height)
{
    const HRESULT result = m_Renderer->Initialize(window, width, height);
    if (FAILED(result))
        return result;
    const HRESULT shadowResult = m_ShadowMapPass.Initialize(*m_Renderer);
    if (FAILED(shadowResult)) return shadowResult;
    std::string renderingMessage;
    if (!RenderingSettings::Load(m_ShadowMapPass, *m_Renderer, renderingMessage))
        OutputDebugStringA((renderingMessage + "\n").c_str());
    const HRESULT inputResult = m_InputManager->Initialize();
    if (FAILED(inputResult))
        return inputResult;
    const HRESULT soundResult = m_SoundManager->Initialize();
    if (FAILED(soundResult))
        return soundResult;
    m_InputManager->SetActive(GetForegroundWindow() == window);
    if (!m_DebugManager->Initialize(window, m_Renderer->GetDevice(), m_Renderer->GetContext()))
        return E_FAIL;
    m_SceneManager->ChangeScene(SceneName::GAME);
    std::string sceneError;
    if (!m_SceneManager->ApplyPendingScene(*this, sceneError))
    {
        OutputDebugStringA((sceneError + "\n").c_str());
        return E_FAIL;
    }
    return S_OK;
}

void Game::Update(float deltaTime)
{
    const auto start = std::chrono::steady_clock::now();
    m_FrameSeconds = deltaTime;
    m_InputManager->Update();
    m_InputActions->Update(*m_InputManager, m_DebugManager->WantsKeyboardInput(), m_DebugManager->WantsMouseInput());
    if (m_InputActions->IsPressed(InputAction::TogglePerformance))
        m_DebugManager->ToggleVisible();
    if (m_InputActions->IsPressed(InputAction::CycleDebugView))
        m_DebugManager->CycleDebugView();
    std::string sceneError;
    if (!m_SceneManager->ApplyPendingScene(*this, sceneError))
        OutputDebugStringA((sceneError + "\n").c_str());
    // 押したフレームだけ予約し、長押しでは連続して場面を切り替えない。
    if (m_InputActions->IsPressed(InputAction::NextScene))
        m_SceneManager->ChangeToNextScene();
    m_ObjectManager->BeginFrame();
    if (SceneBase* scene = m_SceneManager->GetCurrentScene())
    {
        const std::uint64_t sceneRevision = m_SceneManager->GetSceneRevision();
        if (m_LoadedSceneSettingsRevision != sceneRevision)
        {
            std::string settingsMessage;
            if (!RenderingSettings::LoadSceneSettings(*scene, settingsMessage))
                OutputDebugStringA((settingsMessage + "\n").c_str());
            m_LoadedSceneSettingsRevision = sceneRevision;
        }
        scene->Update(*this, deltaTime);
    }
    m_CameraManager->HandleInput();
    m_ObjectManager->Update(deltaTime);
    m_CollisionSystem->Update();
    m_ObjectManager->EndFrame();
    m_CameraManager->Update(deltaTime);
    m_DebugManager->BeginFrame();
    m_UpdateMilliseconds = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count();
}

HRESULT Game::Draw()
{
    const auto start = std::chrono::steady_clock::now();
    const HRESULT drawResult = m_Renderer->BeginFrame();
    if (FAILED(drawResult))
        return drawResult;
    if (SceneBase* scene = m_SceneManager->GetCurrentScene())
    {
        const auto& camera = m_CameraManager->GetCamera();
        auto& objects = *m_ObjectManager;
        // 陰影を先に生成し、その後で場面の相機と光源を設定する。
        m_ShadowMapPass.Render(*m_Renderer, camera, scene->GetDirectionalLight(), objects);
        m_ShadowMapPass.BindForLighting(*m_Renderer);
        m_Renderer->SetCamera(camera);
        m_Renderer->SetDirectionalLight(scene->GetDirectionalLight());
        m_Renderer->SetToonParams(scene->GetToonSettings());
        // 各メッシュの同じ頂点・骨行列から法線を描く。UI には適用しない。
        m_Renderer->SetNormalDebug(m_DebugManager->IsNormalDebugEnabled(), m_DebugManager->GetNormalDebugLength());
        objects.Draw(RenderLayer::World3D, camera);
        // 半透明の 3D 物件は場面の深度を読み取り、深度には書き込まない。
        m_Renderer->SetCamera(camera);
        m_Renderer->SetDepthMode(Renderer::DepthMode::ReadOnly);
        m_Renderer->SetBlendMode(Renderer::BlendMode::Alpha);
        m_Renderer->SetCullMode(D3D11_CULL_NONE);
        m_Renderer->SetTextureAddressMode(Renderer::TextureAddressMode::Clamp);
        objects.Draw(RenderLayer::WorldTransparent, camera);
        m_Renderer->SetNormalDebug(false, m_DebugManager->GetNormalDebugLength());
        // 開発用の Collider 表示は ImGui のオーバーレイへ提出する。
        m_DebugManager->DrawColliders(objects, camera, m_Renderer->GetWidth(), m_Renderer->GetHeight());
        // UI は画面座標で最後に描き、3D の深度には影響されない。
        m_Renderer->SetProjection2D();
        m_Renderer->SetDepthMode(Renderer::DepthMode::Disabled);
        m_Renderer->SetBlendMode(Renderer::BlendMode::Alpha);
        m_Renderer->SetCullMode(D3D11_CULL_NONE);
        m_Renderer->SetTextureAddressMode(Renderer::TextureAddressMode::Clamp);
        objects.Draw(RenderLayer::UI, camera);
        objects.EndFrame();
    }
    const HRESULT textResult = m_Renderer->DrawText();
    if (FAILED(textResult))
        return textResult;
    const SceneBase* scene = m_SceneManager->GetCurrentScene();
    m_DebugManager->Draw(m_Renderer->GetWidth(), m_Renderer->GetHeight(), m_Renderer->GetAdapterName(),
        scene ? GetSceneNameText(scene->GetName()) : "NONE", m_ShadowMapPass, *m_Renderer);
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
    ClearWorld();
    m_SceneManager->Shutdown();
    // Voice を終了してから共有 WAV データのキャッシュを解放する。
    m_SoundManager->Shutdown();
    m_DebugManager->Shutdown();
    m_InputManager->Shutdown();
    m_InputActions->Shutdown();
    // 世界の物件を解放した後、GPU が有効な間に共有リソースを解放する。
    m_ResourceManager->Shutdown();
    m_ShadowMapPass.Shutdown();
    m_Renderer->Shutdown();
}

void Game::ClearWorld()
{
    // 借用対象と接触履歴を先に解除し、正式物件と追加待ち物件の保持を解放する。
    m_CameraManager->Reset();
    m_CollisionSystem->Clear();
    m_ObjectManager->Clear();
    m_DebugManager->ClearObjectSelection();
    m_LoadedSceneSettingsRevision = 0;
}

bool Game::IsMouseLookActive() const
{
    const auto* scene = m_SceneManager->GetCurrentScene();
    return scene && m_CameraManager->UsesMouseLook() && !m_DebugManager->IsVisible();
}
