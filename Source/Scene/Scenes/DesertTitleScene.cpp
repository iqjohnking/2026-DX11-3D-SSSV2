#include "Scene/Scenes/DesertTitleScene.h"

#include "Camera/CameraManager.h"
#include "Core/Game.h"
#include "Cutscene/CutsceneLoader.h"
#include "Input/InputActions.h"
#include "Object/Character/Lucian/LucianCharacter.h"
#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/Definition/SceneDefinitionLoader.h"
#include "Scene/SceneManager.h"

// ===== 準備 =====

bool DesertTitleScene::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    if (m_IsFileLoadPending && !SceneDefinitionLoader::Load(m_SourcePath, m_Definition, error)) return false;
    if (!CutsceneLoader::Load(m_Definition, "title", m_Shots, error)) return false;
    if (!m_UIManager.PreloadLogo(cancelled, error)) return false;
    return SceneDefinitionApplier::PreloadResources(m_Definition, cancelled, error) &&
        StageEnvironment::PreloadResources(m_Definition, cancelled, error);
}

bool DesertTitleScene::Initialize(Game& game, std::string& error)
{
    if (!SceneBase::Initialize(game, error)) return false;
    SceneDefinitionApplier& applier = game.GetSceneDefinitionApplier();
    if (!applier.CreateObjects(game, m_Definition, nullptr, error)) return false;
    m_DefinitionApplier = &applier;
#if defined(_DEBUG)
    m_AppliedSettingsRevision = applier.GetSettingsRevision();
#endif
    m_Definition = {};
    const SceneDefinition& definition = GetDefinition();
    const std::shared_ptr<PlayableCharacterBase> player = applier.GetPlayer();
    if (!player)
    {
        error = "assets/stage/title_desert_20261210/title_desert_20261210.json.playerId: Title requires a player.";
        return false;
    }
    if (!m_Environment.Initialize(definition, error)) return false;

    // 演出は遊びのカメラを預けてから始めるので、関卡と同じ初期カメラを用意する。
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!cameras)
    {
        error = "CameraManager is unavailable.";
        return false;
    }
    const AreaCameraSettings& cameraSettings = definition.CameraProfiles.at(definition.DefaultCameraProfileId);
    cameras->GetCamera().SetView(definition.CameraPosition, definition.CameraTarget);
    cameras->GetCamera().SetPerspective(DirectX::XMConvertToRadians(cameraSettings.FieldOfViewDegrees), definition.NearPlane, definition.FarPlane);
    cameras->ConfigureGameplay(game.GetObjectManager(), player);
    if (!cameras->ApplyAreaCameraSettings(cameraSettings))
    {
        error = "assets/stage/title_desert_20261210/title_desert_20261210.json.camera: invalid initial camera settings.";
        return false;
    }
    // 区画の切り替えはないので、関卡の基本の光源と天気だけを使う。
    BlendLighting(definition.LightingProfiles.at(definition.DefaultLightingProfileId), 0.0f);
    m_Environment.BlendTo(definition.EnvironmentProfiles.at(definition.DefaultEnvironmentProfileId), 0.0f);
    m_Environment.SetWeather(definition.DefaultWeather, definition.Wind, 0.0f);
    m_Environment.UpdateParticles(definition, player->GetWorldPosition());

    m_Cutscenes.Initialize(game, applier);
    if (!PlayTitle(m_Shots))
    {
        error = "cutscene_title.json: could not be played.";
        return false;
    }
    if (!m_UIManager.InitializeLogo(error)) return false;
    if (!game.PlayBackgroundMusic("TitleShowcaseBgm", error))
    {
        error = std::string("BGM を再生できませんでした。\nTitleShowcaseBgm\n") + error;
        return false;
    }
    return true;
}

// ===== 開始 =====

bool DesertTitleScene::PlayTitle(const CutsceneDefinition& shots)
{
    const SceneDefinition& definition = GetDefinition();
    const SceneObjectDefinition* start = definition.FindObject(definition.PlayerId);
    const std::shared_ptr<LucianCharacter> player = std::dynamic_pointer_cast<LucianCharacter>(m_DefinitionApplier->GetPlayer());
    if (!start || !player) return false;

    // 一周ごとに配置へ戻し、歩行とカメラを同じ時点から始める。
    player->ResetActionPresentation(definition.GetObjectWorldTransform(*start));
    // 砂漠を歩く間は剣を背負う。
    player->SetMode(LucianCharacter::Mode::Normal);
    CutsceneDefinition bound = shots;
    std::string error;
    if (!CutsceneLoader::Prepare(bound, definition, false, error) || !m_Cutscenes.Play(bound)) return false;
    player->SetPresentationWalkEnabled(true);
    return true;
}

// ===== 毎フレーム =====

void DesertTitleScene::Update(Game& game, float gameDeltaTime, float realDeltaTime)
{
    SceneBase::Update(game, gameDeltaTime, realDeltaTime);
#if defined(_DEBUG)
    if (m_DefinitionApplier && m_AppliedSettingsRevision != m_DefinitionApplier->GetSettingsRevision())
    {
        m_AppliedSettingsRevision = m_DefinitionApplier->GetSettingsRevision();
        const SceneDefinition& definition = GetDefinition();
        BlendLighting(definition.LightingProfiles.at(definition.DefaultLightingProfileId), 0.0f);
        m_Environment.BlendTo(definition.EnvironmentProfiles.at(definition.DefaultEnvironmentProfileId), 0.0f);
        m_Environment.SetWeather(definition.DefaultWeather, definition.Wind, 0.0f);
        if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
        {
            Camera& camera = cameras->GetCamera();
            camera.SetPerspective(camera.GetFieldOfView(), definition.NearPlane, definition.FarPlane);
        }
    }
#endif
    m_Environment.Update(realDeltaTime);
    UpdateLightingBlend(realDeltaTime);
    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    if (!input) return;

    if (input->IsPressed(InputAction::Quit))
    {
        game.RequestExit();
        return;
    }
    // 開幕のロゴ演出が終わるまでは、次の画面へ進ませない。
    if (!m_UIManager.IsIntroPlaying() && input->IsPressed(InputAction::MenuConfirm))
    {
        if (const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance())
        {
            scenes->ChangeScene(SceneName::GAME);
        }
    }
}

void DesertTitleScene::UpdatePresentation(Game& game, float realDeltaTime)
{
    (void)game;
    // 鏡頭の時間表を最後まで流したら、頭から流し直す。
    if (!m_UIManager.IsIntroPlaying() && m_Cutscenes.Update(realDeltaTime))
    {
        PlayTitle(m_Shots);
    }
    if (const std::shared_ptr<PlayableCharacterBase> player = m_DefinitionApplier ? m_DefinitionApplier->GetPlayer() : nullptr)
    {
        m_Environment.UpdateParticles(GetDefinition(), player->GetWorldPosition());
    }
}

void DesertTitleScene::DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input)
{
    (void)camera;
    (void)input;
    m_UIManager.Draw(renderer, game.GetGamepadIcons(), game.GetUiTexts());
}

#if defined(_DEBUG)
void DesertTitleScene::OnEditorModeChanged(bool isEnabled)
{
    // 演出中は編集カメラへ切り替えられないので、開く前に鏡頭を止める。閉じたら頭から流し直す。
    if (isEnabled)
    {
        m_UIManager.SkipIntro();
        m_Cutscenes.Stop();
        if (const auto player = std::dynamic_pointer_cast<LucianCharacter>(m_DefinitionApplier->GetPlayer()))
        {
            player->SetPresentationWalkEnabled(false);
        }
    }
    else
    {
        PlayTitle(m_Shots);
    }
}

bool DesertTitleScene::PreviewCutscene(const CutsceneDefinition& definition)
{
    // 流れている鏡頭を止めて下書きを流す。終われば UpdatePresentation が標題の鏡頭へ戻す。
    m_Cutscenes.Stop();
    const bool isStarted = (definition.Id == m_Shots.Id) ? PlayTitle(definition) : m_Cutscenes.Play(definition);
    if (isStarted) return true;
    PlayTitle(m_Shots);
    return false;
}

void DesertTitleScene::OnCutsceneSaved(const CutsceneDefinition& definition)
{
    if (definition.Id != m_Shots.Id) return;
    m_Shots = definition;
    // 編集カメラ中は止めたままにし、閉じたときに新しい鏡頭で流す。
    if (m_Cutscenes.IsPlaying())
    {
        m_Cutscenes.Stop();
        PlayTitle(m_Shots);
    }
}
#endif

// ===== 細部 =====

const SceneDefinition& DesertTitleScene::GetDefinition() const
{
    if (m_DefinitionApplier)
    {
        return m_DefinitionApplier->GetAppliedDefinition();
    }
    return m_Definition;
}
