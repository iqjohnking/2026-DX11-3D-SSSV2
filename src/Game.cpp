#include "Game.h"

#if defined(_DEBUG)
#include <chrono>
#endif

#if defined(_DEBUG)
#include "DebugManager.h"
#include "ImGui_SceneEditor.h"
#endif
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
#if defined(_DEBUG)
    m_DebugManager = DebugManager::GetInstance();
#endif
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

    // Debug ビルドでは ImGui と開発用ウィンドウを初期化する。
#if defined(_DEBUG)
    if (!m_DebugManager->Initialize(window, m_Renderer->GetDevice(), m_Renderer->GetContext()))
    {
        return E_FAIL;
    }
#endif

    m_SceneManager->ChangeScene(SceneName::GAME);
    std::string sceneError;
    if (!m_SceneManager->ApplyPendingScene(*this, sceneError))
    {
        OutputDebugStringA((sceneError + "\n").c_str());
#if defined(_DEBUG)
        m_SceneEditor.OnSceneLoadFailed(sceneError);
#endif
        return E_FAIL;
    }

    return S_OK;
}

void Game::Update(float deltaTime)
{
#if defined(_DEBUG)
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    m_FrameSeconds = deltaTime;
#endif

    // 入力を読み取り、開発版だけツールの入力占有を反映する。
    m_InputManager->Update();
#if defined(_DEBUG)
    m_InputActions->Update(
        *m_InputManager,
        m_DebugManager->WantsKeyboardInput(),
        m_DebugManager->WantsMouseInput());
#else
    m_InputActions->Update(*m_InputManager);
#endif

#if defined(_DEBUG)
    if (m_InputActions->IsPressed(InputAction::TogglePerformance))
    {
        m_DebugManager->ToggleVisible();
    }
    if (m_InputActions->IsPressed(InputAction::CycleDebugView))
    {
        m_DebugManager->CycleDebugView();
    }

#endif

    // 前フレームの切り替え予約を適用する。今回の要求は次フレームへ送る。
    std::string sceneError;
    if (!m_SceneManager->ApplyPendingScene(*this, sceneError))
    {
        OutputDebugStringA((sceneError + "\n").c_str());
    }
#if defined(_DEBUG)
    if (m_InputActions->IsPressed(InputAction::NextScene))
    {
        m_SceneManager->ChangeToNextScene();
    }

    // 編集操作は物件の走査前に反映する。遊びの位置は編集稿へ書き戻さない。
    m_SceneEditor.Update(*this);

#endif

    // 更新を始める前に、追加待ちの物件を世界へ反映する。
    m_ObjectManager->ApplyPendingObjects();

    SceneBase* scene = m_SceneManager->GetCurrentScene();

#if defined(_DEBUG)
    // F1 の切替を先に適用し、同じフレームの区画判定と操作可否を揃える。
    m_CameraManager->HandleInput();
#endif
    if (scene)
    {
        scene->Update(*this, deltaTime);
    }

    // 全物件を更新してから衝突を通知し、最後に削除待ちの物件を解放する。
    m_ObjectManager->Update(deltaTime);
    m_CollisionSystem->Update();
    m_ObjectManager->EndFrame();

    m_ParticleManager->Update(deltaTime);

    // 移動後の物件を追従するため、相機の位置更新は後に行う。
    m_CameraManager->Update(deltaTime);

#if defined(_DEBUG)
    // 更新済みの状態で、このフレームの開発用 UI を準備する。
    m_DebugManager->BeginFrame();

    m_UpdateMilliseconds = std::chrono::duration<float, std::milli>(
        std::chrono::steady_clock::now() - start).count();
#endif

}

HRESULT Game::Draw()
{
#if defined(_DEBUG)
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
#endif

    // 描画先を設定し、背景色と深度をクリアする。
    const HRESULT beginFrameResult = m_Renderer->BeginFrame();
    if (FAILED(beginFrameResult))
    {
        return beginFrameResult;
    }

    const SceneBase* scene = m_SceneManager->GetCurrentScene();
    if (scene)
    {
        const Camera& camera = m_CameraManager->GetCamera();
        ObjectManager& objects = *m_ObjectManager;

        // 本描画で使う陰影を先に生成する。
        m_ShadowMapPass.Render(*m_Renderer, camera, scene->GetDirectionalLight(), objects);
        m_ShadowMapPass.BindForLighting(*m_Renderer);

        // 場面の相機と光源を設定し、不透明な 3D 物件を描く。
        m_Renderer->SetCamera(camera);
        m_Renderer->SetDirectionalLight(scene->GetDirectionalLight());
        m_Renderer->SetToonParams(scene->GetToonSettings());
#if defined(_DEBUG)
        m_Renderer->SetNormalDebug(
            m_DebugManager->IsNormalDebugEnabled(),
            m_DebugManager->GetNormalDebugLength());
#endif
        objects.Draw(RenderLayer::World3D, camera);

        // 半透明物件は先に描いた 3D の深度を参照し、深度には書き込まない。
        m_Renderer->SetCamera(camera);
        m_Renderer->SetDepthMode(Renderer::DepthMode::ReadOnly);
        m_Renderer->SetBlendMode(Renderer::BlendMode::Alpha);
        m_Renderer->SetCullMode(D3D11_CULL_NONE);
        m_Renderer->SetTextureAddressMode(Renderer::TextureAddressMode::Clamp);
        objects.Draw(RenderLayer::WorldTransparent, camera);

#if defined(_DEBUG)
        // 粒子は法線表示の対象にしない。
        m_Renderer->SetNormalDebug(false, m_DebugManager->GetNormalDebugLength());
#endif
        m_ParticleManager->Draw();

#if defined(_DEBUG)
        // Collider の図形を提出する。表示は後の Debug UI 描画で行う。
        m_DebugManager->DrawColliders(
            objects,
            camera,
            m_Renderer->GetWidth(),
            m_Renderer->GetHeight());

#endif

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

    // ゲーム内の文字を描画する。
    const HRESULT textResult = m_Renderer->DrawText();
    if (FAILED(textResult))
    {
        return textResult;
    }

#if defined(_DEBUG)
    m_DebugManager->DrawContent(
        m_Renderer->GetWidth(),
        m_Renderer->GetHeight(),
        m_Renderer->GetAdapterName());

    ImGui_SceneEditor::Draw(m_SceneEditor, *this, m_CameraManager->GetCamera(),
        static_cast<float>(m_Renderer->GetWidth()), static_cast<float>(m_Renderer->GetHeight()),
        m_DebugManager->IsVisible());
    m_DebugManager->EndFrame();

#endif

    // 完成した画面を表示する。
#if defined(_DEBUG)
    const std::chrono::steady_clock::time_point presentStart = std::chrono::steady_clock::now();
#endif
    const HRESULT presentResult = m_Renderer->Present();
#if defined(_DEBUG)
    const std::chrono::steady_clock::time_point finish = std::chrono::steady_clock::now();

    // CPU の描画時間と Present の待機時間を分けて記録する。
    m_DebugManager->SetPerformance({
        m_FrameSeconds,
        m_UpdateMilliseconds,
        std::chrono::duration<float, std::milli>(presentStart - start).count(),
        std::chrono::duration<float, std::milli>(finish - presentStart).count()
    });

#endif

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
#if defined(_DEBUG)
    m_SceneEditor = SceneEditor{};
    m_DebugManager->Shutdown();
#endif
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
    m_SceneDefinitionApplier.Clear();
}

bool Game::IsMouseLookActive() const
{
    const SceneBase* scene = m_SceneManager->GetCurrentScene();
#if defined(_DEBUG)
    if (m_DebugManager->IsVisible()) return false;
#endif
    return scene && m_CameraManager->UsesMouseLook();
}
