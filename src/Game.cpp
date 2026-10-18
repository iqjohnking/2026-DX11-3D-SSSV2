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
#include "ObjectManager.h"
#include "CollisionSystem.h"
#include "RenderingSettings.h"
#include "ParticleManager.h"

std::shared_ptr<Game> Game::GetInstance()
{
    static std::shared_ptr<Game> instance(new Game());
    return instance;
}

Game::Game()
{
    m_Renderer = Renderer::GetInstance();
    m_DebugManager = DebugManager::GetInstance();
    m_InputManager = InputManager::GetInstance();
    m_InputActions = InputActions::GetInstance();
    m_SceneManager = SceneManager::GetInstance();
    m_ResourceManager = ResourceManager::GetInstance();
    m_SoundManager = SoundManager::GetInstance();
    m_CameraManager = CameraManager::GetInstance();
    m_ObjectManager = ObjectManager::GetInstance();
    m_CollisionSystem = CollisionSystem::GetInstance();
    m_ParticleManager = ParticleManager::GetInstance();
}

HRESULT Game::Initialize(HWND window, UINT width, UINT height)
{
    const HRESULT rendererResult = m_Renderer->Initialize(window, width, height);
    if (FAILED(rendererResult))
    {
        return rendererResult;
    }

    const HRESULT shadowResult = m_ShadowMapPass.Initialize(*m_Renderer);
    if (FAILED(shadowResult))
    {
        return shadowResult;
    }

    std::string renderingMessage;
    if (!RenderingSettings::Load(m_ShadowMapPass, *m_Renderer, renderingMessage))
    {
        OutputDebugStringA((renderingMessage + "\n").c_str());
    }

    const HRESULT inputResult = m_InputManager->Initialize();
    if (FAILED(inputResult))
    {
        return inputResult;
    }
    m_InputManager->SetActive(GetForegroundWindow() == window);

    const HRESULT soundResult = m_SoundManager->Initialize();
    if (FAILED(soundResult))
    {
        return soundResult;
    }

    if (!m_DebugManager->Initialize(window, m_Renderer->GetDevice(), m_Renderer->GetContext()))
    {
        return E_FAIL;
    }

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

    // 入力を読み取り、開発用表示の切り替えを処理する。
    m_InputManager->Update();
    m_InputActions->Update(
        *m_InputManager,
        m_DebugManager->WantsKeyboardInput(),
        m_DebugManager->WantsMouseInput());

    if (m_InputActions->IsPressed(InputAction::TogglePerformance))
    {
        m_DebugManager->ToggleVisible();
    }
    if (m_InputActions->IsPressed(InputAction::CycleDebugView))
    {
        m_DebugManager->CycleDebugView();
    }

    // 前フレームの切り替え予約を適用する。今回の要求は次フレームへ送る。
    std::string sceneError;
    if (!m_SceneManager->ApplyPendingScene(*this, sceneError))
    {
        OutputDebugStringA((sceneError + "\n").c_str());
    }
    if (m_InputActions->IsPressed(InputAction::NextScene))
    {
        m_SceneManager->ChangeToNextScene();
    }

    // 更新を始める前に、追加待ちの物件を世界へ反映する。
    m_ObjectManager->BeginFrame();

    // 場面の設定は、切り替わった後に一度だけ読み込む。
    SceneBase* scene = m_SceneManager->GetCurrentScene();
    if (scene)
    {
        const std::uint64_t sceneRevision = m_SceneManager->GetSceneRevision();
        if (m_LoadedSceneSettingsRevision != sceneRevision)
        {
            std::string settingsMessage;
            if (!RenderingSettings::LoadSceneSettings(*scene, settingsMessage))
            {
                OutputDebugStringA((settingsMessage + "\n").c_str());
            }
            m_LoadedSceneSettingsRevision = sceneRevision;
        }
    }

    // 場面のルールを更新し、物件更新前に視点モードと操作可否を決める。
    if (scene)
    {
        scene->Update(*this, deltaTime);
    }
    m_CameraManager->HandleInput();

    // 全物件を更新してから衝突を通知し、最後に削除待ちの物件を解放する。
    m_ObjectManager->Update(deltaTime);
    m_CollisionSystem->Update();
    m_ObjectManager->EndFrame();

    m_ParticleManager->Update(deltaTime);

    // 移動後の物件を追従するため、相機の位置更新は後に行う。
    m_CameraManager->Update(deltaTime);

    // 更新済みの状態で、このフレームの開発用 UI を準備する。
    m_DebugManager->BeginFrame();

    m_UpdateMilliseconds = std::chrono::duration<float, std::milli>(
        std::chrono::steady_clock::now() - start).count();
}

HRESULT Game::Draw()
{
    const auto start = std::chrono::steady_clock::now();

    // 描画先を設定し、背景色と深度をクリアする。
    const HRESULT beginFrameResult = m_Renderer->BeginFrame();
    if (FAILED(beginFrameResult))
    {
        return beginFrameResult;
    }

    const SceneBase* scene = m_SceneManager->GetCurrentScene();
    if (scene)
    {
        const auto& camera = m_CameraManager->GetCamera();
        auto& objects = *m_ObjectManager;

        // 本描画で使う陰影を先に生成する。
        m_ShadowMapPass.Render(*m_Renderer, camera, scene->GetDirectionalLight(), objects);
        m_ShadowMapPass.BindForLighting(*m_Renderer);

        // 場面の相機と光源を設定し、不透明な 3D 物件を描く。
        m_Renderer->SetCamera(camera);
        m_Renderer->SetDirectionalLight(scene->GetDirectionalLight());
        m_Renderer->SetToonParams(scene->GetToonSettings());
        m_Renderer->SetNormalDebug(
            m_DebugManager->IsNormalDebugEnabled(),
            m_DebugManager->GetNormalDebugLength());
        objects.Draw(RenderLayer::World3D, camera);

        // 半透明物件は先に描いた 3D の深度を参照し、深度には書き込まない。
        m_Renderer->SetCamera(camera);
        m_Renderer->SetDepthMode(Renderer::DepthMode::ReadOnly);
        m_Renderer->SetBlendMode(Renderer::BlendMode::Alpha);
        m_Renderer->SetCullMode(D3D11_CULL_NONE);
        m_Renderer->SetTextureAddressMode(Renderer::TextureAddressMode::Clamp);
        objects.Draw(RenderLayer::WorldTransparent, camera);

        // 粒子は法線表示の対象にしない。
        m_Renderer->SetNormalDebug(false, m_DebugManager->GetNormalDebugLength());
        m_ParticleManager->Draw();

        // Collider の図形を提出する。表示は後の Debug UI 描画で行う。
        m_DebugManager->DrawColliders(
            objects,
            camera,
            m_Renderer->GetWidth(),
            m_Renderer->GetHeight());

        // ゲーム UI は画面座標で描き、3D の深度を使わない。
        m_Renderer->SetProjection2D();
        m_Renderer->SetDepthMode(Renderer::DepthMode::Disabled);
        m_Renderer->SetBlendMode(Renderer::BlendMode::Alpha);
        m_Renderer->SetCullMode(D3D11_CULL_NONE);
        m_Renderer->SetTextureAddressMode(Renderer::TextureAddressMode::Clamp);
        objects.Draw(RenderLayer::UI, camera);

        // 描画中の削除要求を、物件の走査が終わってから反映する。
        objects.EndFrame();
    }

    // 文字を描いた後、Debug UI を重ねる。
    const HRESULT textResult = m_Renderer->DrawText();
    if (FAILED(textResult))
    {
        return textResult;
    }

    m_DebugManager->Draw(
        m_Renderer->GetWidth(),
        m_Renderer->GetHeight(),
        m_Renderer->GetAdapterName(),
        scene ? GetSceneNameText(scene->GetName()) : "NONE",
        m_ShadowMapPass,
        *m_Renderer);

    // 完成した画面を表示する。
    const auto presentStart = std::chrono::steady_clock::now();
    const HRESULT presentResult = m_Renderer->Present();
    const auto finish = std::chrono::steady_clock::now();

    // CPU の描画時間と Present の待機時間を分けて記録する。
    m_DebugManager->SetPerformance({
        m_FrameSeconds,
        m_UpdateMilliseconds,
        std::chrono::duration<float, std::milli>(presentStart - start).count(),
        std::chrono::duration<float, std::milli>(finish - presentStart).count()
    });

    return presentResult;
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
    m_ParticleManager->Shutdown();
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
    m_ParticleManager->Clear();
    m_DebugManager->ClearObjectSelection();
    m_LoadedSceneSettingsRevision = 0;
}

bool Game::IsMouseLookActive() const
{
    const auto* scene = m_SceneManager->GetCurrentScene();
    return scene && m_CameraManager->UsesMouseLook() && !m_DebugManager->IsVisible();
}
