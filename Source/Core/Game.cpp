#include "Core/Game.h"

#include <Windows.h>
#include <SimpleMath.h>
#include <wrl/client.h>

#include <algorithm>
#if defined(_DEBUG)
#include <chrono>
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
#include "Core/HitVibration.h"
#include "Core/HitVibrationSettingsLoader.h"
#include "Core/PlayerHitFeedback.h"
#include "Core/PlayerHitFeedbackSettingsLoader.h"
#include "Core/JustEvadeFeedback.h"
#include "Core/JustEvadeFeedbackSettingsLoader.h"
#include "Core/SwordKillFeedback.h"
#include "Cutscene/CutsceneSystem.h"
#include "Core/SwordKillFeedbackSettingsLoader.h"
#include "Graphics/Text/TextRenderer.h"
#include "UI/Preferences/PlayerPreferences.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ShaderSlots.h"
#include "Graphics/Particles/ParticleManager.h"
#include "Graphics/Passes/GroundDecalPass.h"
#include "Graphics/Passes/FootprintSettings.h"
#include "Graphics/Passes/FootprintSettingsLoader.h"
#include "Graphics/Passes/PostProcess/FogSettings.h"
#include "Graphics/Passes/Shadow/ShadowMapPass.h"
#include "Graphics/Settings/RenderingSettingsData.h"
#include "Graphics/Settings/RenderingSettingsLoader.h"
#include "Scene/Definition/ObjectOutlineSettingsLoader.h"

#include "Input/InputActions.h"
#include "Input/InputManager.h"

#include "Object/Character/PlayableCharacterBase.h"
#include "Object/Character/Lucian/Effects/LucianSwordTrail.h"
#include "Object/ObjectBase.h"
#include "Object/ObjectManager.h"
#include "Object/Bullet/BulletManager.h"
#include "Object/Character/EnemyManager.h"

#include "Resource/ResourceManager.h"

#include "Scene/SceneFlow/SceneFlowLoader.h"
#include "Scene/SceneBase.h"
#include "Scene/SceneManager.h"
#include "Scene/SceneName.h"

#include "Graphics/Material/Texture.h"
#include "UI/Loading/LoadingScreen.h"
#include "UI/Pause/PauseMenu.h"
#include "UI/UiTextData.h"

// ===== 準備 =====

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
    m_GroundDecalPass = GroundDecalPass::GetInstance();
    // 粒子の地面追従は、問われるたびに衝突の地形を見る。地形の変更は衝突側の快取が拾うので、場面は何もしなくてよい。
    m_ParticleManager->SetGroundHeightQuery([collision = std::weak_ptr<CollisionSystem>(m_CollisionSystem)](float x, float z, DirectX::SimpleMath::Vector3& outNormal) -> std::optional<float>
    {
        const std::shared_ptr<CollisionSystem> current = collision.lock();
        return current ? current->FindTerrainHeight(x, z, outNormal) : std::nullopt;
    });
}

Game::~Game() = default;

HRESULT Game::Initialize(HWND window, UINT width, UINT height, std::string& outError)
{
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

    const HRESULT groundDecalResult = m_GroundDecalPass->Initialize(*m_Renderer);
    if (FAILED(groundDecalResult))
    {
        outError = "地面の予告表示を初期化できませんでした。";
        return groundDecalResult;
    }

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
    HitVibration::Settings = {};
    std::string hitVibrationMessage;
    if (!HitVibrationSettingsLoader::Load(HitVibration::Settings, hitVibrationMessage))
    {
        OutputDebugStringA((hitVibrationMessage + "\n").c_str());
    }
    PlayerHitFeedback::Settings = {};
    std::string playerHitMessage;
    if (!PlayerHitFeedbackSettingsLoader::Load(PlayerHitFeedback::Settings, playerHitMessage))
    {
        OutputDebugStringA((playerHitMessage + "\n").c_str());
    }
    JustEvadeFeedback::Settings = {};
    std::string justEvadeMessage;
    if (!JustEvadeFeedbackSettingsLoader::Load(JustEvadeFeedback::Settings, justEvadeMessage))
    {
        OutputDebugStringA((justEvadeMessage + "\n").c_str());
    }
    SwordKillFeedback::Settings = {};
    std::string swordKillMessage;
    if (!SwordKillFeedbackSettingsLoader::Load(SwordKillFeedback::Settings, swordKillMessage))
    {
        OutputDebugStringA((swordKillMessage + "\n").c_str());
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
    if (!m_BulletLibrary.Initialize(bulletMessage))
    {
        OutputDebugStringA((bulletMessage + "\n").c_str());
    }
    m_Bullets = std::make_unique<BulletManager>(m_BulletLibrary);
    m_Enemies = std::make_unique<EnemyManager>(*m_ObjectManager, *m_Bullets);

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
    PlayerPreferencesController::Callbacks preferenceCallbacks;
    preferenceCallbacks.Apply = [this](const PlayerPreferencesData& preferences) { return ApplyPlayerPreferences(preferences); };
    preferenceCallbacks.ShowMessage = [this](std::optional<UiTextId> message)
    {
        if (m_PauseMenu)
        {
            m_PauseMenu->SetMessage(message);
        }
    };
    m_Preferences.Initialize(window, m_PauseMenu->GetDefinition().Options, std::move(preferenceCallbacks));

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
    m_SceneManager->SetTransitionSettings(m_SceneFlowData.Transition);
    const std::shared_ptr<Texture> white = std::make_shared<Texture>();
    if (!white->CreateWhite() || !m_TransitionFade.Initialize(white, outError))
    {
        if (outError.empty()) outError = "Cannot create the scene transition fade texture.";
        return E_FAIL;
    }
    m_LoadingScreen = std::make_unique<LoadingScreen>();
    if (!m_LoadingScreen || !m_LoadingScreen->Initialize(m_SceneFlowData, outError))
    {
        return E_FAIL;
    }
    m_SceneManager->ChangeScene(SceneName::Title);
    if (!m_SceneManager->ApplyPendingScene(*this, outError))
    {
#if defined(_DEBUG)
        m_SceneEditor.OnSceneLoadFailed(outError);
#endif
        return E_FAIL;
    }

    return S_OK;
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

bool Game::ReloadRenderingSettings(std::string& message, ObjectOutlineSettings* outOutlines)
{
    RenderingSettingsData data;
    ObjectOutlineSettings outlines;
    RenderingSettingsLoader::SectionReader readOutlines;
    if (outOutlines)
    {
        readOutlines = [&outlines](const nlohmann::json& document) { outlines = ObjectOutlineSettingsLoader::Read(document); };
    }
    if (!RenderingSettingsLoader::Load(data, message, readOutlines)) return false;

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

    m_CameraManager->SetCameraPreferences({preferences.IsCameraViewMovementEnabled, preferences.IsLookXInverted,
        preferences.IsLookYInverted, preferences.IsMouseXInverted, preferences.IsMouseYInverted,
        preferences.MouseSensitivity, preferences.LookSensitivity, preferences.AutoTurnSpeed});
    m_SoundManager->SetMasterVolume(preferences.MasterVolume);
    m_SoundManager->SetBgmVolume(preferences.BgmVolume);
    m_SoundManager->SetSeVolume(preferences.SeVolume);
    m_InputActions->SetBindings(preferences.Controls);
    return true;
}

// ===== 開始 =====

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

// ===== 毎フレーム =====

void Game::Update(float realDeltaTime, std::string& outSceneLoadError)
{
    outSceneLoadError.clear();
    if (!std::isfinite(realDeltaTime) || realDeltaTime < 0.0f) return;
#if defined(_DEBUG)
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    m_FrameSeconds = realDeltaTime;
    // 入力を振り分ける前に、このフレームの ImGui の入力占有を更新する。
    m_DebugManager->BeginFrame();
#endif
    m_SoundManager->Update();
    UpdateInput(realDeltaTime);

    // 読み込み画面や次のシーンの準備・初回描画にかかった時間を、フェードや演出に含めない。
    if (std::exchange(m_IsSceneClockResetRequested, false))
    {
        realDeltaTime = 0.0f;
    }
    bool isSceneChanged = false;
    const bool isLoading = UpdateSceneLoading(realDeltaTime, isSceneChanged, outSceneLoadError);
    SceneBase* scene = m_SceneManager->GetCurrentScene();
    m_IsSceneClockResetRequested = isSceneChanged;
    const bool isGameplayActive = !scene || scene->IsGameplayActive();
    // 前の場面が暗くなる間は世界を進めたまま、主役の操作とポーズを止める。
    const bool isChangePending = m_SceneManager->IsChangePending();
    // 読み込み中はメニュー入力にし、失敗画面の戻るを受け付ける。
    SelectInputMode(scene, isGameplayActive && !isLoading && !isChangePending);
#if defined(_DEBUG)
    UpdateSceneEditor(scene, isLoading, isGameplayActive);
#endif

    // 開閉のフレームも世界を進めず、メニュー操作をゲームへ漏らさない。
    const bool isPauseFrame = isLoading || isSceneChanged || (isGameplayActive && !isChangePending && UpdatePauseMenu(realDeltaTime));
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
        controlMode = UpdateEditorMode(controlMode);
#endif
        // このフレームの命中が始める振動を、始めから減らさないように先に進める。
        HitVibration::Tick(realDeltaTime);
        UpdateWorld(scene, controlMode, isGameplayActive, isHitStopFrame, realDeltaTime);
        // 被弾の画面の乱れは実時間で進め、ヒットストップ中も続ける。
        PlayerHitFeedback::Tick(realDeltaTime);
        SwordKillFeedback::Tick(realDeltaTime);

        // 移動後のオブジェクトを追従するため、カメラの位置更新は後に行う。
        m_CameraManager->Update(realDeltaTime);
    }
    else if (controlMode == ControlMode::Photo)
    {
        m_CameraManager->UpdatePhotoMode(realDeltaTime);
    }

    m_CameraManager->UpdateOcclusion(realDeltaTime);

    // ポーズと読み込みの間は止める。キーボードとマウスで操作している間は、置いてあるゲームパッドを鳴らさない。
    const bool isVibrationEnabled = !isPauseFrame && m_InputActions->IsGamepadLastUsed();
    m_InputManager->SetVibration(isVibrationEnabled ? HitVibration::GetLowFrequency() : 0.0f,
        isVibrationEnabled ? HitVibration::GetHighFrequency() : 0.0f);

#if defined(_DEBUG)
    DrawToolLayout(controlMode);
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
        const HRESULT worldResult = DrawWorld(*scene, camera);
        if (FAILED(worldResult)) return worldResult;
        DrawWorldOverlayAndUI(*scene, camera);

        // 描画中の削除要求を、オブジェクトの走査が終わってから反映する。
        m_ObjectManager->EndFrame();
        m_Enemies->EndFrame();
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
        m_PauseMenu->Draw(*m_Renderer, m_Preferences.GetCurrent(), m_UiTexts, m_GamepadIcons, m_Preferences.GetMaxResolution());
        const HRESULT menuText = m_Renderer->DrawText();
        if (FAILED(menuText)) return menuText;
    }

    const float fadeAlpha = m_SceneManager->GetFadeAlpha();
    if (fadeAlpha > 0.0f)
    {
        const float width = static_cast<float>(m_Renderer->GetWidth());
        const float height = static_cast<float>(m_Renderer->GetHeight());
        if (m_TransitionFade.SetSize({width, height}) && m_TransitionFade.SetColor({0.0f, 0.0f, 0.0f, fadeAlpha}))
        {
            m_Renderer->BeginUI();
            m_TransitionFade.SetWorldPosition({width * 0.5f, height * 0.5f, 0.0f});
            m_TransitionFade.Draw();
        }
    }

#if defined(_DEBUG)
    DrawTools(scene, camera, isLoading);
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

// ===== 終了 =====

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
    m_Enemies.reset();
    m_Bullets.reset();
    m_BulletLibrary.Shutdown();
    m_ParticleManager->Shutdown();
    m_LoadingScreen.reset();
    m_GamepadIcons.Shutdown();
    m_ResourceManager->Shutdown();
    m_Preferences.SaveIfDirty();
    if (m_PauseMenu)
    {
        m_PauseMenu->Shutdown();
    }
    m_PauseMenu.reset();
    m_GroundDecalPass->Shutdown();
    m_DisplayPass.Shutdown();
    m_PostProcess.Shutdown();
    m_ShadowMapPass.Shutdown();
    m_Renderer->Shutdown();
}

void Game::ClearWorld()
{
    HitStop::Clear();
    HitVibration::Clear();
    PlayerHitFeedback::Clear();
    SwordKillFeedback::Clear();
    JustEvadeFeedback::Clear();
#if defined(_DEBUG)
    m_SceneEditor.SetEnabled(false);
#endif
    if (m_PauseMenu)
    {
        m_PauseMenu->Close();
    }
    m_Preferences.SaveIfDirty();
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
    m_FootprintTracker.Clear();
    m_FootprintMap.Clear();
    m_SceneDefinitionApplier.Clear();
    // オブジェクトが弾と敵の管理を参照しなくなってから作り直す。
    m_Enemies.reset();
    m_Bullets = std::make_unique<BulletManager>(m_BulletLibrary);
    m_Enemies = std::make_unique<EnemyManager>(*m_ObjectManager, *m_Bullets);
}

// ===== 細部 =====

void Game::UpdateInput(float realDeltaTime)
{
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
}

bool Game::UpdateSceneLoading(float realDeltaTime, bool& outIsSceneChanged, std::string& outSceneLoadError)
{
    // 前フレームの切り替え予約を適用する。今回の要求は次フレームへ送る。
    const bool isPreviouslyLoading = m_SceneManager->IsLoading();
    const std::uint64_t sceneRevision = m_SceneManager->GetSceneRevision();
    std::string sceneError;
    m_SceneManager->UpdateFade(realDeltaTime);
    if (!m_SceneManager->ApplyPendingScene(*this, sceneError))
    {
        outSceneLoadError = sceneError;
        OutputDebugStringA((sceneError + "\n").c_str());
#if defined(_DEBUG)
        m_SceneEditor.OnSceneLoadFailed(sceneError);
#endif
    }
    const bool isLoading = m_SceneManager->IsLoading();
    outIsSceneChanged = sceneRevision != m_SceneManager->GetSceneRevision() || (isPreviouslyLoading && !isLoading);
    if (isLoading)
    {
        if (m_LoadingScreen)
        {
            if (!isPreviouslyLoading || outIsSceneChanged)
            {
                m_LoadingScreen->Restart();
            }
            m_LoadingScreen->Update(realDeltaTime);
        }
        if (!m_SceneManager->GetLoadError().empty() && m_InputActions->IsPressed(InputAction::MenuBack))
        {
            m_SceneManager->ChangeScene(SceneName::StartMenuTitle);
        }
    }
    return isLoading;
}

#if defined(_DEBUG)
// F1 の編集は関卡ファイルを持つ場面だけで使う。遊び中かどうかは問わない。
static bool IsStageEditable(const SceneBase* scene)
{
    return scene && !scene->GetSourcePath().empty();
}
#endif

void Game::SelectInputMode(const SceneBase* scene, bool isGameplayActive)
{
    // ポーズメニューの更新前に、現在の画面が受け取る入力を選ぶ。
#if defined(_DEBUG)
    if (m_SceneEditor.IsEnabled() && !IsStageEditable(scene))
    {
        m_CameraManager->SetEditorCameraEnabled(false);
        m_SceneEditor.SetEnabled(false);
    }
#endif
    const bool isMenuInput = !isGameplayActive || (scene && scene->GetName() != SceneName::GAME) ||
        (m_PauseMenu && m_PauseMenu->IsOpen());
    m_InputActions->SetInputMode(isMenuInput ? InputActions::InputMode::Menu : InputActions::InputMode::Player);
}

#if defined(_DEBUG)
void Game::UpdateSceneEditor(const SceneBase* scene, bool isLoading, bool isGameplayActive)
{
    if (!isLoading && (isGameplayActive || (scene && (scene->GetName() == SceneName::Title || scene->GetName() == SceneName::ShowcaseTitle))) && m_InputActions->IsPressed(InputAction::NextScene))
    {
        m_SceneManager->ChangeToNextScene();
    }

    // 編集操作はオブジェクトの走査前に反映する。遊びの位置は編集稿へ書き戻さない。
    if (!isLoading)
    {
        m_SceneEditor.Update(*this);
    }
}
#endif

bool Game::UpdatePauseMenu(float realDeltaTime)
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
    const PlayerPreferencesData& current = m_Preferences.GetCurrent();
    PlayerPreferencesData proposed = current;
    const PauseMenu::Command command = m_PauseMenu->Update(*m_InputActions, current, proposed, m_Preferences.GetMaxResolution(), realDeltaTime);
    switch (command)
    {
    case PauseMenu::Command::BeginPhoto:
        if (m_CameraManager->BeginPhotoMode(m_PauseMenu->GetDefinition().PhotoCamera))
        {
            m_PauseMenu->EnterPhotoMode();
        }
        else
        {
            m_PauseMenu->SetMessage(UiTextId::PauseMessagePhotoFailed);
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
            m_SceneManager->ChangeScene(SceneName::Title);
        }
        break;
    case PauseMenu::Command::PreferencesChanged:
        if (proposed.WindowMode != current.WindowMode || proposed.Resolution != current.Resolution)
        {
            m_Preferences.RequestDisplaySettings(proposed);
            break;
        }
        // 適用できたときだけ採用する。失敗時は現在の設定のまま変わらない。
        if (!m_Preferences.Change(proposed))
        {
            m_PauseMenu->SetMessage(UiTextId::PauseMessageSettingsKept);
            break;
        }
        m_PauseMenu->SetMessage(std::nullopt);
        break;
    default:
        break;
    }
    // 操作のたびではなく、メニューを閉じた時点でまとめて保存する。
    if (!m_PauseMenu->IsOpen())
    {
        m_Preferences.SaveIfDirty();
    }
    return true;
}

#if defined(_DEBUG)
Game::ControlMode Game::UpdateEditorMode(ControlMode controlMode)
{
    // F1 のモード変更を、プレイヤーとカメラの更新前に反映する。上端の列での切替も同じ処理を通す。
    const bool isEditorToggleClicked = m_SceneEditor.ConsumeModeToggleRequest();
    SceneBase* scene = m_SceneManager->GetCurrentScene();
    const bool isEditorAvailable = (controlMode == ControlMode::Gameplay || controlMode == ControlMode::Presentation) &&
        IsStageEditable(scene);
    if (isEditorAvailable && (m_InputActions->IsPressed(InputAction::ToggleEditorMode) || isEditorToggleClicked))
    {
        const bool isEditorEnabled = !m_SceneEditor.IsEnabled();
        if (isEditorEnabled)
        {
            scene->OnEditorModeChanged(true);
        }
        if (m_CameraManager->SetEditorCameraEnabled(isEditorEnabled))
        {
            m_SceneEditor.SetEnabled(isEditorEnabled);
            if (!isEditorEnabled)
            {
                scene->OnEditorModeChanged(false);
            }
        }
        else
        {
            if (isEditorEnabled)
            {
                scene->OnEditorModeChanged(false);
            }
            OutputDebugStringA("Failed to switch editor mode.\n");
        }
    }
    if (isEditorAvailable && m_SceneEditor.IsEnabled())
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
    return controlMode;
}
#endif

void Game::UpdateWorld(SceneBase* scene, ControlMode controlMode, bool isGameplayActive, bool isHitStopFrame, float realDeltaTime)
{
    const float gameTimeScale = PreparePlayer(controlMode, isGameplayActive, isHitStopFrame);
    // 精密回避の放射ぼかしはスローの間だけ掛ける。波紋とともに実時間で進める。
    JustEvadeFeedback::Tick(realDeltaTime, gameTimeScale < 1.0f);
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
        else
        {
            const bool isWorldRunning = !scene || scene->IsWorldRunning();
            if (isWorldRunning)
            {
                const float gameDeltaTime = worldRealDeltaTime * gameTimeScale;
                // 全オブジェクトを更新してから衝突を通知し、最後に削除待ちのオブジェクトを解放する。
                m_CollisionSystem->BeginFrame();
                // 運鏡はゲーム時間で進める。オブジェクトの更新より先に進め、このフレームのイベントが始めた運鏡は次のフレームから重みを持つ。
                m_CameraManager->UpdateShots(gameDeltaTime);
                m_ObjectManager->Update(gameDeltaTime, worldRealDeltaTime);
                // 弾も移動区間を提出してから、全オブジェクトの接触をまとめて判定する。
                m_Bullets->Update(gameDeltaTime);
                m_CollisionSystem->Update();
                m_ObjectManager->EndFrame();
                m_Enemies->EndFrame();
                m_Bullets->EndFrame();
                m_ParticleManager->Update(gameDeltaTime);
                const bool hasFootprintTerrain = scene && scene->HasFootprintTerrain();
                m_FootprintTracker.Update(*m_ObjectManager, hasFootprintTerrain ? &m_FootprintMap : nullptr);
                if (hasFootprintTerrain)
                {
                    m_FootprintMap.AddElapsed(gameDeltaTime);
                }
            }
            // 演出は世界の更新の後に進め、このフレームの位置からカメラを決める。
            if (scene && !scene->IsGameplayActive())
            {
                scene->UpdatePresentation(*this, realDeltaTime);
                if (!isWorldRunning)
                {
                    m_ParticleManager->Update(worldRealDeltaTime);
                }
            }
        }
    }
}

// isGameplayActive は開発版のデバッグ死亡だけが使う。
float Game::PreparePlayer(ControlMode controlMode, [[maybe_unused]] bool isGameplayActive, bool isHitStopFrame)
{
    // 主役の精密回避によるスロー。世界の更新にだけ掛け、カメラと UI は実時間のまま。
    float gameTimeScale = 1.0f;
    if (const std::shared_ptr<PlayableCharacterBase> player = m_SceneDefinitionApplier.GetPlayer();
        player && player->IsActive() && m_ObjectManager->FindObject(player->GetId()) == player.get())
    {
        gameTimeScale = player->GetGameTimeScale();
        player->SetGameInputEnabled(controlMode == ControlMode::Gameplay);
        if (isHitStopFrame)
        {
            player->LatchInputDuringHitStop();
        }
        player->ApplyAppearancePreferences(
            {m_Preferences.GetCurrent().SkirtMotion == PlayerPreferencesData::kSkirtMotionBoneSpring});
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
    return gameTimeScale;
}

#if defined(_DEBUG)
void Game::DrawToolLayout(ControlMode controlMode)
{
    // 更新済みの状態で、このフレームの開発用 UI を準備する。
    ScenePlacementTool& placementTool = m_SceneEditor.GetPlacementTool();
    ImGui_ToolLayout::EditorStatus editorStatus;
    editorStatus.IsAvailable = (controlMode == ControlMode::Gameplay || controlMode == ControlMode::Presentation ||
        controlMode == ControlMode::Editor) && IsStageEditable(m_SceneManager->GetCurrentScene());
    editorStatus.IsEnabled = m_SceneEditor.IsEnabled();
    editorStatus.IsSimulating = m_SceneEditor.IsSimulationEnabled();
    editorStatus.CanCancelOperation = placementTool.IsPlacingOrMoving();
    editorStatus.IsAreaSelectionEnabled = placementTool.IsAreaSelectionEnabled();
    editorStatus.Operation = placementTool.GetOperationName();
    editorStatus.ClickHint = placementTool.GetClickHint();
    const ImGui_ToolLayout::BarRequests barRequests = m_DebugManager->DrawToolLayout(editorStatus);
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
}
#endif

HRESULT Game::DrawWorld(SceneBase& scene, const Camera& camera)
{
    ObjectManager& objects = *m_ObjectManager;

    // 足跡の画像を玩家の足元へ合わせて更新し、地形の shader へ渡す。描画先は呼ぶ前の状態へ戻る。
    const bool hasFootprintTerrain = scene.HasFootprintTerrain();
#if defined(_DEBUG)
    m_FootprintMap.SetDebugCoverageVisible(hasFootprintTerrain && m_DebugManager->IsGizmoEnabled(GizmoCategory::FootprintCoverage));
#endif
    if (hasFootprintTerrain)
    {
        const std::shared_ptr<PlayableCharacterBase> footprintCenter = m_SceneDefinitionApplier.GetPlayer();
        const HRESULT footprintResult = m_FootprintMap.Update(*m_Renderer,
            footprintCenter ? footprintCenter->GetWorldPosition() : camera.GetPosition());
        if (FAILED(footprintResult)) return footprintResult;
    }
    m_FootprintMap.Bind(*m_Renderer, hasFootprintTerrain && scene.IsFootprintDrawingEnabled());

    // 光源と環境は同じ日夜比率で描く。
    const float daylight = scene.GetDaylight();
    const float night = 1.0f - daylight;
    const EnvironmentData environment = scene.GetEnvironment(night);
    const DirectionalLightSettings light = scene.GetRenderLight(night, environment.SurfaceSaturation);
    const HRESULT sceneResult = m_PostProcess.BeginScene(*m_Renderer, environment.Sky, &camera);
    if (FAILED(sceneResult))
    {
        return sceneResult;
    }

    // 本描画で使う陰影を先に生成する。陰影パスは描画先を HDR へ戻す。
    m_ShadowMapPass.Render(*m_Renderer, camera, light, daylight, [&objects] { objects.DrawShadow(); });
    m_ShadowMapPass.BindForLighting(*m_Renderer, daylight);

    // 場面のカメラと光源を設定し、不透明な 3D オブジェクトを描く。
    m_Renderer->BeginOpaque(camera);
    m_Renderer->SetDirectionalLight(light);
    m_Renderer->SetToonParams(scene.GetToonSettings());
#if defined(_DEBUG)
    m_Renderer->SetNormalDebug(
        m_DebugManager->IsGizmoEnabled(GizmoCategory::Normals),
        m_DebugManager->GetNormalDebugLength());
#endif
    objects.Draw(RenderLayer::World3D, camera);
    // 不透明な弾は深度を書き、後の半透明・粒子に遮蔽を残す。
    m_Bullets->DrawOpaque();
    // 屈折用の画像を取り出す前に、不透明物と空にだけ霧をかける。
    const HRESULT fogResult = m_PostProcess.ApplyFog(*m_Renderer, camera, environment.Fog);
    if (FAILED(fogResult)) return fogResult;

    const auto worldObjects = objects.GetObjects();
    const bool hasRefraction = std::any_of(worldObjects.begin(), worldObjects.end(), [](const std::shared_ptr<ObjectBase>& object)
    {
        const LucianSwordTrail* trail = dynamic_cast<const LucianSwordTrail*>(object.get());
        return trail && trail->IsActive() && trail->HasRefractiveSegments();
    });
    ID3D11DeviceContext* context = m_Renderer->GetContext();
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> worldTarget;
    if (hasRefraction)
    {
        ID3D11ShaderResourceView* sceneColor = m_PostProcess.CaptureSceneColor(*m_Renderer);
        ID3D11ShaderResourceView* sceneDepth = m_Renderer->GetDepthShaderResource();
        ID3D11DepthStencilView* readOnlyDepth = m_Renderer->GetReadOnlyDepthTarget();
        if (!context || !sceneColor || !sceneDepth || !readOnlyDepth) return E_UNEXPECTED;

        // 深度テストを残したまま、屈折先の深度もシェーダーで読む。
        context->OMGetRenderTargets(1, worldTarget.GetAddressOf(), nullptr);
        ID3D11RenderTargetView* target = worldTarget.Get();
        if (!target) return E_UNEXPECTED;

        context->OMSetRenderTargets(1, &target, readOnlyDepth);
        context->PSSetShaderResources(ShaderSlots::kSceneColor, 1, &sceneColor);
        context->PSSetShaderResources(ShaderSlots::kRefractionDepth, 1, &sceneDepth);
    }

    // 半透明は HDR 内で混色し、先に描いた 3D の深度には書き込まない。
    m_Renderer->BeginTransparent(camera);
    objects.Draw(RenderLayer::WorldTransparent, camera);
    if (hasRefraction)
    {
        // 後処理と粒子が使う前に、色と深度の読み取りを解除する。
        ID3D11ShaderResourceView* emptyView = nullptr;
        context->PSSetShaderResources(ShaderSlots::kSceneColor, 1, &emptyView);
        context->PSSetShaderResources(ShaderSlots::kRefractionDepth, 1, &emptyView);
        ID3D11RenderTargetView* target = worldTarget.Get();
        context->OMSetRenderTargets(1, &target, m_Renderer->GetDepthTarget());
    }
    m_Bullets->DrawTranslucent();

#if defined(_DEBUG)
    // 粒子は法線表示の対象にしない。
    m_Renderer->SetNormalDebug(false, m_DebugManager->GetNormalDebugLength());
#endif
    m_ParticleManager->Draw(environment.SandTint);

    // Bloom・Tone Mapping・調色・FXAA を適用し、操作用表示だけを後から重ねる。暫停の画面の後ろでは乱さない。
    m_PostProcess.GetScreenGlitchPass().SetParameters(IsPaused() ? ScreenGlitchParameters{} : PlayerHitFeedback::GetGlitch());
    m_PostProcess.GetRipplePass().SetParameters(IsPaused() ? RippleParameters{} :
        JustEvadeFeedback::GetRipple(camera, static_cast<float>(m_Renderer->GetWidth()), static_cast<float>(m_Renderer->GetHeight())));
    m_PostProcess.GetRadialBlurPass().SetStrength(IsPaused() ? 0.0f :
        std::max({SwordKillFeedback::GetBlurStrength(), JustEvadeFeedback::GetBlurStrength(), CutsceneSystem::GetBlurStrength()}));
    return m_PostProcess.Execute(*m_Renderer);
}

void Game::DrawWorldOverlayAndUI(SceneBase& scene, const Camera& camera)
{
    ObjectManager& objects = *m_ObjectManager;

    // 着地点などの表示は露出の影響を受けず、3D の深度による遮蔽だけを使う。
    m_Renderer->BeginWorldOverlay(camera);
    objects.Draw(RenderLayer::WorldOverlay, camera);

    // ゲーム UI は画面座標で描き、3D の深度を使わない。被弾の揺れは HUD の画像と文字を同じだけずらす。
    DirectX::SimpleMath::Vector2 hudOffset;
    if (!IsPaused())
    {
        hudOffset = PlayerHitFeedback::GetHudOffset() * (static_cast<float>(m_Renderer->GetHeight()) / 1080.0f);
    }
    m_Renderer->BeginUI(hudOffset);
    TextRenderer* text = m_Renderer->GetTextRenderer();
    if (text)
    {
        text->SetOffset(hudOffset);
    }
    const bool isHudVisible = IsHudVisible();
    if (isHudVisible)
    {
        objects.Draw(RenderLayer::UI, camera);
    }
    bool isSceneUiNeeded = isHudVisible;
#if defined(_DEBUG)
    // フォトモードで HUD を隠していても、F3 の HUD 編集は使える。
    isSceneUiNeeded = isHudVisible || IsToolUIVisible();
#endif
    if (isSceneUiNeeded && m_InputActions)
    {
        scene.DrawUI(*this, *m_Renderer, camera, *m_InputActions);
    }
    if (text)
    {
        text->SetOffset({});
    }
    m_Renderer->SetProjection2D();
}

#if defined(_DEBUG)
void Game::DrawTools(const SceneBase* scene, const Camera& camera, bool isLoading)
{
    const float outputWidth = static_cast<float>(m_Renderer->GetOutputWidth());
    const float outputHeight = static_cast<float>(m_Renderer->GetOutputHeight());
    const float displayScale = std::min(outputWidth / static_cast<float>(m_Renderer->GetWidth()),
        outputHeight / static_cast<float>(m_Renderer->GetHeight()));
    const float displayWidth = static_cast<float>(m_Renderer->GetWidth()) * displayScale;
    const float displayHeight = static_cast<float>(m_Renderer->GetHeight()) * displayScale;
    if (!isLoading)
    {
        const bool isToolUiVisible = IsToolUIVisible();
        const bool isPauseMenuOpen = m_PauseMenu && m_PauseMenu->IsOpen();
        if (isToolUiVisible || !isPauseMenuOpen)
        {
            m_DebugManager->DrawContent(
                m_Renderer->GetOutputWidth(),
                m_Renderer->GetOutputHeight(),
                m_Renderer->GetAdapterName(),
                m_SceneEditor,
                m_ShadowMapPass);
        }
        // 一般の視窗はどの場面でも出す。関卡の編集と配置の Gizmo は関卡ファイルを持つ場面だけ。
        if (!IsStageEditable(scene)) return;

        ImGui_SceneEditor::Draw(m_SceneEditor, *this, isToolUiVisible);
        if (m_InputActions->GetInputMode() == InputActions::InputMode::CameraOnly)
        {
            m_SceneEditor.GetPlacementTool().UpdateAndDraw(m_SceneEditor, m_SceneDefinitionApplier,
                camera, *m_InputActions, displayWidth, displayHeight);
        }
        if (!isPauseMenuOpen && m_ObjectManager && m_CameraManager)
        {
            m_DebugManager->DrawGizmos(*m_ObjectManager, *m_Bullets, m_SceneEditor, m_SceneDefinitionApplier,
                camera, static_cast<UINT>(displayWidth), static_cast<UINT>(displayHeight));
        }
    }
}
#endif

HRESULT Game::Resize(UINT width, UINT height)
{
    return m_Renderer->Resize(width, height);
}

bool Game::HasOutputTarget() const
{
    return m_Renderer && m_Renderer->GetOutputTarget();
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

bool Game::IsHudVisible() const
{
    return !m_PauseMenu || m_PauseMenu->IsHudVisible();
}

#if defined(_DEBUG)
bool Game::IsToolUIVisible() const
{
    return m_DebugManager && m_DebugManager->IsVisible();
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
