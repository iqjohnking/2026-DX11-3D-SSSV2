#include "Core/Game.h"

#include <Windows.h>
#include <SimpleMath.h>

#include <algorithm>
#if defined(_DEBUG)
#include <chrono>y94
#include <ratio>
#endif
#include <cmath>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#if defined(_DEBUG)
#include "Collision/HitInfo.h"
#include "Tools/Debug/DebugManager.h"
#include "Tools/Editor/Scene/ImGui_SceneEditor.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/Editor/Scene/ScenePlacementTool.h"
#include "Tools/ImGui_ToolLayout.h"
#endif
#include "Audio/SoundDefinition.h"
#include "Audio/SoundDefinitionsLoader.h"
#include "Audio/SoundManager.h"

#include "Camera/Camera.h"
#include "Camera/CameraManager.h"
#include "Camera/GameplayCameraSettings.h"
#include "Camera/GameplayCameraSettingsLoader.h"

#include "Collision/CollisionSystem.h"
#include "Core/HitStop.h"
#include "Core/HitStopSettingsLoader.h"
#include "Core/Preferences/PlayerPreferences.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ObjectOutlineSettings.h"
#include "Graphics/Particles/ParticleManager.h"
#include "Graphics/Passes/FootprintSettings.h"
#include "Graphics/Passes/FootprintSettingsLoader.h"
#include "Graphics/Passes/PostProcess/DistanceFogSettings.h"
#include "Graphics/Passes/Shadow/ShadowMapPass.h"
#include "Graphics/Settings/RenderingSettingsData.h"
#include "Graphics/Settings/RenderingSettingsLoader.h"

#include "Input/InputActions.h"
#include "Input/InputManager.h"

#include "Object/Character/PlayableCharacterBase.h"
#include "Object/ObjectBase.h"
#include "Object/ObjectManager.h"
#include "Object/Projectile/BulletManager.h"

#include "Resource/ResourceManager.h"

#include "Scene/Flow/SceneFlowLoader.h"
#include "Scene/SceneBase.h"
#include "Scene/SceneManager.h"
#include "Scene/SceneName.h"

#include "UI/Loading/LoadingScreen.h"
#include "UI/Pause/PauseMenu.h"
#include "UI/UiTextData.h"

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
    m_BulletManager = BulletManager::GetInstance();
}

Game::~Game() = default;

HRESULT Game::Initialize(HWND window, UINT width, UINT height, std::string& outError)
{
    m_Window = window;
    outError.clear();
    const HRESULT rendererResult = m_Renderer->Initialize(window, width, height);
    if (FAILED(rendererResult))
    {
        outError = "描画システムを初期化できませんでした。";
        return rendererResult;
    }

    const HRESULT shadowResult = m_ShadowMapPass.Initialize(*m_Renderer);
    if (FAILED(shadowResult))
    {
        outError = "シャドウマップを初期化できませんでした。";
        return shadowResult;
    }

    const HRESULT postProcessResult = m_PostProcess.Initialize(*m_Renderer);
    if (FAILED(postProcessResult))
    {
        outError = "ポストプロセスを初期化できませんでした。";
        return postProcessResult;
    }

    const HRESULT displayResult = m_DisplayPass.Initialize(*m_Renderer, "shader/DisplayScalePS.cso", 16);
    if (FAILED(displayResult)) return displayResult;

    std::string renderingMessage;
    if (!ReloadRenderingSettings(renderingMessage))
    {
        OutputDebugStringA((renderingMessage + "\n").c_str());
    }

    // 読めない場合は鍵名を含む誤りを出し、足跡を使わずに続ける（設定は無効のまま）。
    FootprintSettings footprintSettings;
    std::string footprintMessage;
    if (!FootprintSettingsLoader::Load(footprintSettings, footprintMessage))
    {
        OutputDebugStringA(("Footprints are disabled: " + footprintMessage + "\n").c_str());
    }
    m_FootprintMap.SetSettings(footprintSettings);
    m_FootprintTracker.SetSettings(footprintSettings);

    HitStop::Settings = {};
    std::string hitStopMessage;
    if (!HitStopSettingsLoader::Load(HitStop::Settings, hitStopMessage))
    {
        OutputDebugStringA((hitStopMessage + "\n").c_str());
    }

    m_CameraManager->SetGameplayCameraSettings({});
    std::string cameraMessage;
    if (!ReloadGameplayCameraSettings(cameraMessage))
    {
        OutputDebugStringA((cameraMessage + "\n").c_str());
    }
#if defined(_DEBUG)
    m_GameplayCameraSettingsMessage = cameraMessage;
    m_IsGameplayCameraReloadRequested = false;
#endif

    // 弾の外見を読めない場合は、弾を使う敵が作成時に失敗を報告する。
    std::string bulletMessage;
    if (!m_BulletManager->Initialize(bulletMessage))
    {
        OutputDebugStringA((bulletMessage + "\n").c_str());
    }

    const HRESULT inputResult = m_InputManager->Initialize();
    if (FAILED(inputResult))
    {
        outError = "入力システムを初期化できませんでした。";
        return inputResult;
    }
    m_InputManager->SetActive(GetForegroundWindow() == window);

    const HRESULT soundResult = m_SoundManager->Initialize();
    if (FAILED(soundResult))
    {
        outError = "音声システムを初期化できませんでした。";
        return soundResult;
    }

    std::vector<SoundDefinition> soundDefinitions;
    if (!SoundDefinitionsLoader::Load(soundDefinitions, outError))
    {
        return E_FAIL;
    }
    for (const SoundDefinition& definition : soundDefinitions)
    {
        std::vector<std::shared_ptr<const SoundData>> variants;
        for (const std::string& file : definition.Files)
        {
            std::shared_ptr<const SoundData> sound = m_ResourceManager->LoadSound(file, outError);
            if (!sound)
            {
                return E_FAIL;
            }
            variants.push_back(std::move(sound));
        }
        if (!m_SoundManager->RegisterSound(definition.Name, variants, outError, definition.Settings))
        {
            outError = "音声を登録できませんでした。\n" + outError;
            return E_FAIL;
        }
    }

    if (!UiTextLoader::Load(m_UiTexts, outError))
    {
        return E_FAIL;
    }
    if (!m_GamepadIcons.Initialize(outError))
    {
        return E_FAIL;
    }
    m_PauseMenu = std::make_unique<PauseMenu>();
    if (!m_PauseMenu->Initialize(outError))
    {
        return E_FAIL;
    }
    // 保存済みの設定が壊れていれば元ファイルを残し、中性値で続ける。
    std::string preferenceError;
    if (!PlayerPreferences::Load(m_PlayerPreferences, m_PauseMenu->GetDefinition().Options, preferenceError))
    {
        OutputDebugStringA((preferenceError + "\n").c_str());
        m_PauseMenu->SetMessage("設定ファイルを読み込めませんでした。");
    }
    if (!ApplyPlayerPreferences(m_PlayerPreferences))
    {
        m_PlayerPreferences = PlayerPreferencesData{};
        ApplyPlayerPreferences(m_PlayerPreferences);
        m_PauseMenu->SetMessage("保存した表示設定を適用できなかったため、初期設定を使用します。");
    }

    // Debug ビルドでは ImGui と開発用ウィンドウを初期化する。
#if defined(_DEBUG)
    if (!m_DebugManager->Initialize(window, m_Renderer->GetDevice(), m_Renderer->GetContext()))
    {
        outError = "開発ツールを初期化できませんでした。";
        return E_FAIL;
    }
#endif

    if (!SceneFlowLoader::Load(m_SceneFlowData, outError))
    {
        return E_FAIL;
    }
    m_LoadingScreen = std::make_unique<LoadingScreen>();
    if (!m_LoadingScreen || !m_LoadingScreen->Initialize(m_SceneFlowData, outError))
    {
        return E_FAIL;
    }
    m_SceneManager->ChangeScene(SceneName::TitleShowcase);
    if (!m_SceneManager->ApplyPendingScene(*this, outError))
    {
#if defined(_DEBUG)
        m_SceneEditor.OnSceneLoadFailed(outError);
#endif
        return E_FAIL;
    }

    return S_OK;
}

bool Game::PlayBackgroundMusic(const std::string& name, std::string& error)
{
    error.clear();
    // 同じ曲はリトライや再初期化で頭から再生し直さない。
    if (m_BackgroundMusic.IsPlaying(name) || m_BackgroundMusic.Play(name))
    {
        return true;
    }
    if (!m_SoundManager->HasSound(name))
    {
        error = "この音声名は登録されていません。";
        return false;
    }
    error = "音声の再生を開始できませんでした。";
    return false;
}

void Game::Update(float realDeltaTime, std::string& outSceneLoadError)
{
    outSceneLoadError.clear();
    if (!std::isfinite(realDeltaTime) || realDeltaTime < 0.0f) return;
#if defined(_DEBUG)
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    m_FrameSeconds = realDeltaTime;
#endif
    m_SoundManager->Update();

    // 入力を読み取り、開発版だけツールの入力占有を反映する。
    m_InputManager->Update();
#if defined(_DEBUG)
    m_InputActions->Update(
        *m_InputManager,
        realDeltaTime,
        m_DebugManager->IsKeyboardInputCaptured(),
        m_DebugManager->IsMouseInputCaptured());
#else
    m_InputActions->Update(*m_InputManager, realDeltaTime);
#endif

#if defined(_DEBUG)
    if (m_IsGameplayCameraReloadRequested)
    {
        m_IsGameplayCameraReloadRequested = false;
        ReloadGameplayCameraSettings(m_GameplayCameraSettingsMessage);
    }
    if (m_InputActions->IsPressed(InputAction::TogglePerformance))
    {
        m_DebugManager->ToggleVisible();
    }
    if (m_InputActions->IsPressed(InputAction::ToggleGizmos))
    {
        m_DebugManager->ToggleGizmos();
    }

#endif

    // 前フレームの切り替え予約を適用する。今回の要求は次フレームへ送る。
    const bool isPreviouslyLoading = m_SceneManager->IsLoading();
    const std::uint64_t sceneRevision = m_SceneManager->GetSceneRevision();
    std::string sceneError;
    if (!m_SceneManager->ApplyPendingScene(*this, sceneError))
    {
        outSceneLoadError = sceneError;
        OutputDebugStringA((sceneError + "\n").c_str());
#if defined(_DEBUG)
        m_SceneEditor.OnSceneLoadFailed(sceneError);
#endif
    }
    const bool isLoading = m_SceneManager->IsLoading();
    const bool isSceneChanged = sceneRevision != m_SceneManager->GetSceneRevision() || (isPreviouslyLoading && !isLoading);
    if (isLoading)
    {
        if (m_LoadingScreen)
        {
            if (!isPreviouslyLoading || isSceneChanged)
            {
                m_LoadingScreen->Restart();
            }
            m_LoadingScreen->Update(realDeltaTime);
        }
        if (!m_SceneManager->GetLoadError().empty() && m_InputActions->IsPressed(InputAction::Pause))
        {
            m_SceneManager->ChangeScene(SceneName::TITLE);
        }
    }
    SceneBase* scene = m_SceneManager->GetCurrentScene();
    const bool isGameplayActive = !scene || scene->IsGameplayActive();
    // ポーズメニューの更新前に、現在の画面が受け取る入力を選ぶ。
#if defined(_DEBUG)
    if (m_SceneEditor.IsEnabled() && !isGameplayActive)
    {
        m_CameraManager->SetEditorCameraEnabled(false);
        m_SceneEditor.SetEnabled(false);
    }
#endif
    const bool isMenuInput = !isGameplayActive || (scene && scene->GetName() != SceneName::GAME) ||
        (m_PauseMenu && m_PauseMenu->IsOpen());
    m_InputActions->SetInputMode(isMenuInput ? InputActions::InputMode::Menu : InputActions::InputMode::Player);
#if defined(_DEBUG)
    if (!isLoading && (isGameplayActive || (scene && scene->GetName() == SceneName::TitleShowcase)) && m_InputActions->IsPressed(InputAction::NextScene))
    {
        m_SceneManager->ChangeToNextScene();
    }

    // 編集操作はオブジェクトの走査前に反映する。遊びの位置は編集稿へ書き戻さない。
    if (!isLoading && isGameplayActive)
    {
        m_SceneEditor.Update(*this);
    }

#endif

    // 開閉のフレームも世界を進めず、メニュー操作をゲームへ漏らさない。
    const bool isPauseFrame = isLoading || isSceneChanged || (isGameplayActive && UpdatePauseMenu());
    ControlMode controlMode = ControlMode::Gameplay;
    if (isPauseFrame)
    {
        controlMode = (m_PauseMenu && m_PauseMenu->IsPhotoMode()) ? ControlMode::Photo : ControlMode::PauseMenu;
    }
    else if (!isGameplayActive)
    {
        controlMode = ControlMode::Presentation;
    }
    // 開閉フレームもメニュー入力として扱い、同じ押下を世界に渡さない。
    if (isPauseFrame)
    {
        m_InputActions->SetInputMode(InputActions::InputMode::Menu);
    }
    if (!isPauseFrame)
    {
        // 残り時間がこのフレームで尽きても、世界の再開は次のフレームから。
        const bool isHitStopFrame = isGameplayActive && HitStop::IsActive();
        if (!isHitStopFrame)
        {
            // 更新を始める前に、追加待ちのオブジェクトを世界へ反映する。
            m_ObjectManager->ApplyPendingObjects();
        }

#if defined(_DEBUG)
        // F1 のモード変更を、プレイヤーとカメラの更新前に反映する。上端の列での切替も同じ処理を通す。
        const bool isEditorToggleClicked = m_SceneEditor.ConsumeModeToggleRequest();
        if (controlMode == ControlMode::Gameplay && (m_InputActions->IsPressed(InputAction::ToggleEditorMode) || isEditorToggleClicked))
        {
            const bool isEditorEnabled = !m_SceneEditor.IsEnabled();
            if (m_CameraManager->SetEditorCameraEnabled(isEditorEnabled))
            {
                m_SceneEditor.SetEnabled(isEditorEnabled);
            }
            else
            {
                OutputDebugStringA("Failed to switch editor mode.\n");
            }
        }
        if (controlMode == ControlMode::Gameplay && m_SceneEditor.IsEnabled())
        {
            controlMode = ControlMode::Editor;
            m_InputActions->SetInputMode(InputActions::InputMode::CameraOnly);
            if (m_InputActions->IsPressed(InputAction::EditorToggleSimulation))
            {
                m_SceneEditor.SetSimulationEnabled(!m_SceneEditor.IsSimulationEnabled());
            }
            if (m_InputActions->IsPressed(InputAction::EditorStepFrame))
            {
                m_SceneEditor.RequestStep();
            }
        }
#endif
        // 主役の精密回避によるスロー。世界の更新にだけ掛け、カメラと UI は実時間のまま。
        float gameTimeScale = 1.0f;
        if (const std::shared_ptr<PlayableCharacterBase> player = m_SceneDefinitionApplier.GetPlayer();
            player && player->IsActive() && m_ObjectManager->FindObject(player->GetId()) == player.get())
        {
            gameTimeScale = player->GetGameTimeScale();
            player->SetGameInputEnabled(controlMode == ControlMode::Gameplay);
            player->ApplyPlayerPreferences(m_PlayerPreferences);
            player->SetGameplayCamera(m_CameraManager->IsGameplayCameraActive() ? &m_CameraManager->GetCamera() : nullptr,
                m_CameraManager->GetGameplayMovementYaw());
#if defined(_DEBUG)
            if (isGameplayActive && !isHitStopFrame && controlMode == ControlMode::Gameplay && player->IsAlive() &&
                m_InputActions->IsPressed(InputAction::DebugPlayerDeath))
            {
                HitInfo hit{};
                hit.Attack.Damage = player->GetHealth();
                player->TakeHit(hit);
            }
#endif
        }
        if (scene)
        {
            scene->UpdateUI(realDeltaTime);
            if (!isHitStopFrame)
            {
                scene->Update(*this, realDeltaTime);
            }
        }

        float worldRealDeltaTime = realDeltaTime;
#if defined(_DEBUG)
        // 編集中の停止はメニューと分け、カメラと編集の反映だけ続ける。
        // 停止中の 1 フレーム送りは、実経過時間ではなく 1/60 秒で進め、毎回同じ結果にする。
        const bool isEditorStep = m_SceneEditor.ConsumeStepRequest() && m_SceneEditor.IsEnabled() &&
            !m_SceneEditor.IsSimulationEnabled();
        if (isEditorStep)
        {
            worldRealDeltaTime = 1.0f / 60.0f;
        }
        if (!m_SceneEditor.IsEnabled() || m_SceneEditor.IsSimulationEnabled() || isEditorStep)
#endif
        {
            if (isHitStopFrame)
            {
                HitStop::Tick(worldRealDeltaTime);
            }
            else if (!scene || scene->IsGameplayActive())
            {
                const float gameDeltaTime = worldRealDeltaTime * gameTimeScale;
                // 全オブジェクトを更新してから衝突を通知し、最後に削除待ちのオブジェクトを解放する。
                m_CollisionSystem->BeginFrame();
                m_ObjectManager->Update(gameDeltaTime, worldRealDeltaTime);
                // 弾も移動区間を提出してから、全オブジェクトの接触をまとめて判定する。
                m_BulletManager->Update(gameDeltaTime);
                m_CollisionSystem->Update();
                m_ObjectManager->EndFrame();
                m_BulletManager->EndFrame();
                m_ParticleManager->Update(gameDeltaTime);
                if (scene && scene->HasFootprintTerrain())
                {
                    m_FootprintTracker.Update(*m_ObjectManager, m_FootprintMap);
                    m_FootprintMap.AddElapsed(gameDeltaTime);
                }
            }
            else
            {
                scene->UpdatePresentation(*this, realDeltaTime);
                m_ParticleManager->Update(worldRealDeltaTime);
            }
        }

        // 移動後のオブジェクトを追従するため、カメラの位置更新は後に行う。
        m_CameraManager->Update(realDeltaTime);
    }
    else if (controlMode == ControlMode::Photo)
    {
        m_CameraManager->UpdatePhotoMode(realDeltaTime);
    }

    m_CameraManager->UpdateOcclusion(realDeltaTime);

#if defined(_DEBUG)
    // 更新済みの状態で、このフレームの開発用 UI を準備する。
    ScenePlacementTool& placementTool = m_SceneEditor.GetPlacementTool();
    ImGui_ToolLayout::EditorStatus editorStatus;
    editorStatus.IsAvailable = controlMode == ControlMode::Gameplay || controlMode == ControlMode::Editor;
    editorStatus.IsEnabled = m_SceneEditor.IsEnabled();
    editorStatus.IsSimulating = m_SceneEditor.IsSimulationEnabled();
    editorStatus.CanCancelOperation = placementTool.IsPlacingOrMoving();
    editorStatus.IsAreaSelectionEnabled = placementTool.IsAreaSelectionEnabled();
    editorStatus.Operation = placementTool.GetOperationName();
    editorStatus.ClickHint = placementTool.GetClickHint();
    const ImGui_ToolLayout::BarRequests barRequests = m_DebugManager->BeginFrame(!m_PauseMenu || !m_PauseMenu->IsOpen(), editorStatus);
    if (barRequests.IsEditorToggled)
    {
        m_SceneEditor.RequestModeToggle();
    }
    if (barRequests.IsOperationCancelled)
    {
        placementTool.Reset();
    }
    if (barRequests.IsSelectionTargetToggled)
    {
        placementTool.SetAreaSelectionEnabled(!editorStatus.IsAreaSelectionEnabled);
    }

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

    const bool isLoading = m_SceneManager->IsLoading();
    if (isLoading && m_LoadingScreen && m_Renderer->BeginLoadingScreen())
    {
        m_LoadingScreen->Draw(*m_Renderer, m_GamepadIcons, m_UiTexts, m_SceneManager->GetLoadError());
    }
    SceneBase* scene = m_SceneManager->GetCurrentScene();
    const Camera camera = m_CameraManager->GetRenderCamera();
    if (scene && !isLoading)
    {
        ObjectManager& objects = *m_ObjectManager;

        // 足跡の画像を玩家の足元へ合わせて更新し、地形の shader へ渡す。描画先は呼ぶ前の状態へ戻る。
        const bool hasFootprintTerrain = scene->HasFootprintTerrain();
        if (hasFootprintTerrain)
        {
            const std::shared_ptr<PlayableCharacterBase> footprintCenter = m_SceneDefinitionApplier.GetPlayer();
            const HRESULT footprintResult = m_FootprintMap.Update(*m_Renderer,
                footprintCenter ? footprintCenter->GetTransform().GetPosition() : camera.GetPosition());
            if (FAILED(footprintResult)) return footprintResult;
        }
        m_FootprintMap.Bind(*m_Renderer, hasFootprintTerrain && scene->IsFootprintDrawingEnabled());

        // 3D 世界と半透明エフェクトを HDR へ描き、まとめて後処理する。
        const HRESULT sceneResult = m_PostProcess.BeginScene(*m_Renderer, scene->GetBackgroundColor(),
            &camera, scene->GetSkyboxTexture());
        if (FAILED(sceneResult))
        {
            return sceneResult;
        }

        // 本描画で使う陰影を先に生成する。陰影パスは描画先を HDR へ戻す。
        m_ShadowMapPass.Render(*m_Renderer, camera, scene->GetDirectionalLight(), objects);
        m_ShadowMapPass.BindForLighting(*m_Renderer);

        // 場面のカメラと光源を設定し、不透明な 3D オブジェクトを描く。
        m_Renderer->BeginOpaque(camera);
        m_Renderer->SetDirectionalLight(scene->GetDirectionalLight());
        m_Renderer->SetToonParams(scene->GetToonSettings());
#if defined(_DEBUG)
        m_Renderer->SetNormalDebug(
            m_DebugManager->IsGizmoEnabled(GizmoCategory::Normals),
            m_DebugManager->GetNormalDebugLength());
#endif
        objects.Draw(RenderLayer::World3D, camera);
        // 不透明な弾は深度を書き、後の半透明・粒子に遮蔽を残す。
        m_BulletManager->DrawOpaque();
        // 距離霧は不透明物の深度だけで決める。深度を書かない半透明・粒子には掛けない。
        // 低空の紗幕も同じ全画面処理で重ねる。霧の色は背景色なので、背景色が無ければ霧だけ省く。
        const std::optional<DistanceFogSettings> fog = scene->GetDistanceFog();
        const std::optional<DustVeilSettings> veil = scene->GetDustVeil();
        const std::optional<DirectX::SimpleMath::Color> fogColor = scene->GetBackgroundColor();
        if ((fog && fogColor) || veil)
        {
            const HRESULT fogResult = m_PostProcess.ApplyDistanceFog(*m_Renderer, camera, (fog && fogColor) ? &*fog : nullptr,
                veil ? &*veil : nullptr, fogColor.value_or(DirectX::SimpleMath::Color{}));
            if (FAILED(fogResult)) return fogResult;
        }

        // 半透明は HDR 内で混色し、先に描いた 3D の深度には書き込まない。
        m_Renderer->BeginTransparent(camera);
        objects.Draw(RenderLayer::WorldTransparent, camera);
        m_BulletManager->DrawTranslucent();

#if defined(_DEBUG)
        // 粒子は法線表示の対象にしない。
        m_Renderer->SetNormalDebug(false, m_DebugManager->GetNormalDebugLength());
#endif
        m_ParticleManager->Draw();

        // Bloom・Tone Mapping・調色・FXAA を適用し、操作用表示だけを後から重ねる。
        const HRESULT postProcessResult = m_PostProcess.Execute(*m_Renderer);
        if (FAILED(postProcessResult)) return postProcessResult;

        // 着地点などの表示は露出の影響を受けず、3D の深度による遮蔽だけを使う。
        m_Renderer->BeginWorldOverlay(camera);
        objects.Draw(RenderLayer::WorldOverlay, camera);

        // ゲーム UI は画面座標で描き、3D の深度を使わない。
        m_Renderer->BeginUI();
        if (!m_PauseMenu || m_PauseMenu->IsHudVisible())
        {
            objects.Draw(RenderLayer::UI, camera);
            // 3D と同じ当フレームの Camera を渡し、HUD 非表示は場面 UI にも適用する。
            if (m_InputActions)
            {
                scene->DrawUI(*this, *m_Renderer, camera, *m_InputActions);
            }
        }

        // 描画中の削除要求を、オブジェクトの走査が終わってから反映する。
        objects.EndFrame();
    }

    // ゲーム内の文字を描画する。
    const HRESULT textResult = m_Renderer->DrawText();
    if (FAILED(textResult))
    {
        return textResult;
    }

    // 色塊は PauseMenu::Draw の中で PauseMenuView が作り、PauseMenuRenderer が画面へ描く。
    // 世界と HUD の文字を出した後に重ね、メニューの文字はこの直後の DrawText で最前面に出す。
    if (m_PauseMenu && m_PauseMenu->IsOpen())
    {
        m_PauseMenu->Draw(*m_Renderer, m_PlayerPreferences, m_UiTexts, m_GamepadIcons, GetMaxResolution());
        const HRESULT menuText = m_Renderer->DrawText();
        if (FAILED(menuText)) return menuText;
    }

#if defined(_DEBUG)
    const float outputWidth = static_cast<float>(m_Renderer->GetOutputWidth());
    const float outputHeight = static_cast<float>(m_Renderer->GetOutputHeight());
    const float displayScale = std::min(outputWidth / static_cast<float>(m_Renderer->GetWidth()),
        outputHeight / static_cast<float>(m_Renderer->GetHeight()));
    const float displayWidth = static_cast<float>(m_Renderer->GetWidth()) * displayScale;
    const float displayHeight = static_cast<float>(m_Renderer->GetHeight()) * displayScale;
    if (!isLoading && (!m_PauseMenu || !m_PauseMenu->IsOpen()) && (!scene || scene->IsGameplayActive()))
    {
        m_DebugManager->DrawContent(
            m_Renderer->GetOutputWidth(),
            m_Renderer->GetOutputHeight(),
            m_Renderer->GetAdapterName(),
            m_SceneEditor);
        ImGui_SceneEditor::Draw(m_SceneEditor, *this, m_DebugManager->IsVisible());
        if (m_SceneEditor.IsEnabled())
        {
            m_SceneEditor.GetPlacementTool().UpdateAndDraw(m_SceneEditor, m_SceneDefinitionApplier,
                camera, *m_InputActions, displayWidth, displayHeight);
        }
        if (scene && m_ObjectManager && m_CameraManager)
        {
            m_DebugManager->DrawGizmos(*m_ObjectManager, m_SceneEditor, m_SceneDefinitionApplier,
                camera, static_cast<UINT>(displayWidth), static_cast<UINT>(displayHeight));
        }
    }
#endif
    const float displayParams[4] = {static_cast<float>(m_Renderer->GetOutputWidth()),
        static_cast<float>(m_Renderer->GetOutputHeight()), 0.0f, 0.0f};
    static_assert(sizeof(displayParams) == 16);
    const HRESULT displayResult = m_DisplayPass.Execute(*m_Renderer, m_Renderer->GetRenderView(),
        m_Renderer->GetOutputTarget(), m_Renderer->GetOutputWidth(), m_Renderer->GetOutputHeight(), displayParams);
    if (FAILED(displayResult)) return displayResult;
#if defined(_DEBUG)
    m_DebugManager->EndFrame();
#endif

    // 完成した画面を表示する。
#if defined(_DEBUG)
    const std::chrono::steady_clock::time_point presentStart = std::chrono::steady_clock::now();
#endif
    const HRESULT presentResult = m_Renderer->Present();
    if (SUCCEEDED(presentResult) && isLoading)
    {
        m_SceneManager->NotifyFramePresented();
    }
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

bool Game::HasOutputTarget() const
{
    return m_Renderer && m_Renderer->GetOutputTarget();
}

void Game::Shutdown()
{
    ClearWorld();
    m_SceneManager->Shutdown();
    // Voice を終了してから共有 WAV データのキャッシュを解放する。
    m_BackgroundMusic.Stop();
    m_SoundManager->Shutdown();
#if defined(_DEBUG)
    m_SceneEditor = SceneEditor{};
    m_DebugManager->Shutdown();
#endif
    m_InputManager->Shutdown();
    m_InputActions->Shutdown();
    // 世界のオブジェクトを解放した後、GPU が有効な間に共有リソースを解放する。
    // 弾は命中特效の発射元を持つため、粒子より先に解放する。
    m_BulletManager->Shutdown();
    m_ParticleManager->Shutdown();
    m_LoadingScreen.reset();
    m_GamepadIcons.Shutdown();
    m_ResourceManager->Shutdown();
    SavePreferencesIfDirty();
    if (m_PauseMenu)
    {
        m_PauseMenu->Shutdown();
    }
    m_PauseMenu.reset();
    m_DisplayPass.Shutdown();
    m_PostProcess.Shutdown();
    m_ShadowMapPass.Shutdown();
    m_Renderer->Shutdown();
}

void Game::ClearWorld()
{
    HitStop::Clear();
#if defined(_DEBUG)
    m_SceneEditor.SetEnabled(false);
#endif
    if (m_PauseMenu)
    {
        m_PauseMenu->Close();
    }
    SavePreferencesIfDirty();
    m_CameraManager->EndPhotoMode();
    m_SoundManager->SetBgmDucking(1.0f);
    // 借用対象と接触履歴を先に解除し、正式オブジェクトと追加待ちオブジェクトの保持を解放する。
    if (const std::shared_ptr<PlayableCharacterBase> player = m_SceneDefinitionApplier.GetPlayer())
    {
        player->SetGameplayCamera(nullptr);
    }
    m_CameraManager->Reset();
    m_CollisionSystem->Clear();
    m_ObjectManager->Clear();
    m_ParticleManager->Clear();
    m_BulletManager->Clear();
    m_FootprintTracker.Clear();
    m_FootprintMap.Clear();
    m_SceneDefinitionApplier.Clear();
}

bool Game::IsMouseLookActive() const
{
    if (m_PauseMenu && m_PauseMenu->IsOpen())
    {
        return m_PauseMenu->IsPhotoMode() && m_InputActions->IsDown(InputAction::CameraLookDrag);
    }
#if defined(_DEBUG)
    if (m_SceneEditor.IsEnabled())
    {
        return m_InputActions->IsDown(InputAction::CameraLookDrag);
    }
#endif

    const SceneBase* scene = m_SceneManager->GetCurrentScene();
#if defined(_DEBUG)
    if (m_DebugManager->IsVisible()) return false;
#endif
    return scene && scene->IsGameplayActive() && m_CameraManager->IsMouseLookEnabled();
}


#if defined(_DEBUG)
bool Game::IsToolUIVisible() const
{
    return m_DebugManager && m_DebugManager->IsVisible() && (!m_PauseMenu || !m_PauseMenu->IsOpen());
}
#endif

bool Game::IsPaused() const
{
#if defined(_DEBUG)
    if (m_SceneEditor.IsEnabled() && !m_SceneEditor.IsSimulationEnabled()) return true;
#endif
    return m_PauseMenu && m_PauseMenu->IsOpen();
}
bool Game::ConsumeExitRequest()
{
    const bool isRequested = m_IsExitRequested;
    m_IsExitRequested = false;
    return isRequested;
}

bool Game::ReloadRenderingSettings(std::string& message, ObjectOutlineSettings* outOutlines)
{
    RenderingSettingsData data;
    ObjectOutlineSettings outlines;
    ObjectOutlineSettings* requestedOutlines = outOutlines ? &outlines : nullptr;
    if (!RenderingSettingsLoader::Load(data, message, requestedOutlines)) return false;

    // GPU 資源を作れた場合だけ、残りの設定も反映する。
    if (!m_ShadowMapPass.SetSettings(*m_Renderer, data.Shadow))
    {
        message = "Cannot apply shadow quality; previous resources preserved.";
        return false;
    }
    m_PostProcess.GetToneMappingPass().SetSettings(data.ToneMapping);
    m_PostProcess.GetBloomPass().SetSettings(data.Bloom);
    m_PostProcess.GetColorGradingPass().SetSettings(data.ColorGrading);
    m_PostProcess.GetFxaaPass().SetSettings(data.Fxaa);
    m_Renderer->SetDefaultAlphaDither(data.DefaultAlphaDither);
    if (outOutlines)
    {
        *outOutlines = outlines;
    }
    return true;
}

bool Game::ReloadGameplayCameraSettings(std::string& message)
{
    GameplayCameraSettings settings;
    if (!GameplayCameraSettingsLoader::Load(settings, message)) return false;

    m_CameraManager->SetGameplayCameraSettings(settings);
    return true;
}

bool Game::ApplyPlayerPreferences(const PlayerPreferencesData& preferences)
{
    // 画質は先に検証し、GPU 資源を作れない場合は他の選択値も変更しない。
    if (!m_ShadowMapPass.SetPlayerQuality(*m_Renderer, preferences.ShadowQuality)) return false;

    m_CameraManager->SetPlayerPreferences(preferences);
    m_SoundManager->SetMasterVolume(preferences.MasterVolume);
    m_SoundManager->SetBgmVolume(preferences.BgmVolume);
    m_SoundManager->SetSeVolume(preferences.SeVolume);
    return true;
}
#if defined(_DEBUG)
void Game::SetFrameLimit(int limit)
{
    if (limit < 0 || limit > 2 || limit == m_PlayerPreferences.FrameLimit) return;
    m_PlayerPreferences.FrameLimit = limit;
    m_IsPreferencesDirty = true;
    SavePreferencesIfDirty();
}
#endif

int Game::GetMaxResolution() const
{
    const HMONITOR monitor = MonitorFromWindow(m_Window, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!monitor || !GetMonitorInfoW(monitor, &info)) return 0;
    const int width = info.rcMonitor.right - info.rcMonitor.left;
    const int height = info.rcMonitor.bottom - info.rcMonitor.top;
    int maximum = 0;
    for (int index = 1; index < static_cast<int>(std::size(PlayerPreferences::kResolutionWidths)); ++index)
    {
        if (PlayerPreferences::kResolutionWidths[index] <= width && PlayerPreferences::kResolutionHeights[index] <= height)
        {
            maximum = index;
        }
    }
    return maximum;
}

HRESULT Game::SetRenderSize(int resolution)
{
    if (resolution < 0 || resolution >= static_cast<int>(std::size(PlayerPreferences::kResolutionWidths))) return E_INVALIDARG;
    const UINT oldWidth = m_Renderer->GetWidth();
    const UINT oldHeight = m_Renderer->GetHeight();
    HRESULT result = m_Renderer->SetRenderSize(PlayerPreferences::kResolutionWidths[resolution],
        PlayerPreferences::kResolutionHeights[resolution]);
    if (FAILED(result)) return result;
    result = m_PostProcess.BeginScene(*m_Renderer);
    if (SUCCEEDED(result))
    {
        result = m_PostProcess.Execute(*m_Renderer);
    }
    if (FAILED(result))
    {
        m_Renderer->SetRenderSize(oldWidth, oldHeight);
        m_PostProcess.BeginScene(*m_Renderer);
    }
    return result;
}

void Game::RequestDisplaySettings(const PlayerPreferencesData& preferences)
{
    m_PendingDisplaySettings = preferences;
    m_PendingDisplaySettings.Resolution = std::min(preferences.Resolution, GetMaxResolution());
    m_HasPendingDisplaySettings = true;
}

bool Game::CompleteDisplaySettings(bool isApplied)
{
    m_HasPendingDisplaySettings = false;
    if (!isApplied)
    {
        m_DisplaySettingsMessage = "表示設定を適用できませんでした。";
        if (m_PauseMenu)
        {
            m_PauseMenu->SetMessage(m_DisplaySettingsMessage);
        }
        return false;
    }
    if (!ApplyPlayerPreferences(m_PendingDisplaySettings))
    {
        m_DisplaySettingsMessage = "表示設定を適用できませんでした。";
        if (m_PauseMenu)
        {
            m_PauseMenu->SetMessage(m_DisplaySettingsMessage);
        }
        return false;
    }
    m_DisplaySettingsMessage.clear();
    m_PlayerPreferences = m_PendingDisplaySettings;
    m_IsPreferencesDirty = true;
    if (m_PauseMenu)
    {
        m_PauseMenu->SetMessage(std::string());
    }
    SavePreferencesIfDirty();
    return true;
}

void Game::RecordDisplayRestoreFailure(int windowMode, int resolution)
{
    // 他の選択値は ApplyPlayerPreferences が変えていないので、画面の二項目だけ実際に合わせる。
    m_PlayerPreferences.WindowMode = windowMode;
    m_PlayerPreferences.Resolution = resolution;
    m_IsPreferencesDirty = true;
    SavePreferencesIfDirty();
    m_DisplaySettingsMessage = "表示設定を元に戻せませんでした。";
    if (m_PauseMenu)
    {
        m_PauseMenu->SetMessage(m_DisplaySettingsMessage);
    }
}

bool Game::UpdatePauseMenu()
{
    if (!m_PauseMenu) return false;

    const SceneBase* scene = m_SceneManager->GetCurrentScene();
    if (!m_PauseMenu->IsOpen())
    {
        if (!scene || scene->GetName() != SceneName::GAME || !scene->CanPause() || !m_InputActions->IsPressed(InputAction::Pause)) return false;

        m_PauseMenu->Open(ShadowMapPass::ToPlayerQuality(m_ShadowMapPass.GetSettings()));
        m_CameraManager->ClearHitShake();
        m_SoundManager->SetBgmDucking(m_PauseMenu->GetDefinition().BgmDucking);
        return true;
    }
    PlayerPreferencesData proposed = m_PlayerPreferences;
    const PauseMenu::Command command = m_PauseMenu->Update(*m_InputActions, m_PlayerPreferences, proposed, GetMaxResolution());
    switch (command)
    {
    case PauseMenu::Command::BeginPhoto:
#if defined(_DEBUG)
        if (m_SceneEditor.IsEnabled())
        {
            m_PauseMenu->SetMessage("ゲームに戻って F1 で編集モードを終了してから、フォトモードを開いてください。");
            break;
        }
#endif
        if (m_CameraManager->BeginPhotoMode(m_PauseMenu->GetDefinition().PhotoCamera))
        {
            m_PauseMenu->EnterPhotoMode();
        }
        else
        {
            m_PauseMenu->SetMessage("フォトモードを開けませんでした。");
        }
        break;
    case PauseMenu::Command::EndPhoto:
        m_CameraManager->EndPhotoMode();
        break;
    case PauseMenu::Command::Resume:
    case PauseMenu::Command::ReturnToTitle:
        m_CameraManager->EndPhotoMode();
        m_SoundManager->SetBgmDucking(1.0f);
        if (command == PauseMenu::Command::ReturnToTitle)
        {
            m_SceneManager->ChangeScene(SceneName::TitleShowcase);
        }
        break;
    case PauseMenu::Command::PreferencesChanged:
        if (proposed.WindowMode != m_PlayerPreferences.WindowMode || proposed.Resolution != m_PlayerPreferences.Resolution)
        {
            RequestDisplaySettings(proposed);
            break;
        }
        // 適用できたときだけ採用する。失敗時は現在の設定のまま変わらない。
        if (!ApplyPlayerPreferences(proposed))
        {
            m_PauseMenu->SetMessage("表示設定を適用できなかったため、変更前の設定を維持しました。");
            break;
        }
        m_PlayerPreferences = proposed;
        m_IsPreferencesDirty = true;
        m_PauseMenu->SetMessage(std::string());
        break;
    default:
        break;
    }
    // 操作のたびではなく、メニューを閉じた時点でまとめて保存する。
    if (!m_PauseMenu->IsOpen())
    {
        SavePreferencesIfDirty();
    }
    return true;
}

void Game::SavePreferencesIfDirty()
{
    if (!m_IsPreferencesDirty || !m_PauseMenu) return;

    std::string error;
    if (!PlayerPreferences::Save(m_PlayerPreferences, m_PauseMenu->GetDefinition().Options, error))
    {
        // 待ち状態を残し、次の ClearWorld / Shutdown で再度保存を試みる。
        OutputDebugStringA(("Player preferences were not saved: " + error + "\n").c_str());
        return;
    }
    m_IsPreferencesDirty = false;
}
