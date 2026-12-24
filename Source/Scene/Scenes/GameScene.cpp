#include "Scene/Scenes/GameScene.h"

#include <algorithm>
#include <utility>

#include <Windows.h>

#include "Camera/Camera.h"

#include "Core/Game.h"

#include "Input/InputActions.h"

#include "Object/Character/EnemyManager.h"
#include "Object/Character/PlayableCharacterBase.h"

#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/SceneFlow/SceneFlowLoader.h"
#include "Scene/SceneManager.h"

using DirectX::SimpleMath::Vector2;
using DirectX::SimpleMath::Vector3;

// ===== 準備 =====

GameScene::GameScene(SceneDefinition definition, std::string sourcePath)
    : m_Stage(std::move(definition), std::move(sourcePath))
{
}

bool GameScene::Initialize(Game& game, std::string& error)
{
    if (!SceneBase::Initialize(game, error) || !m_UIManager.Initialize(game.GetUiTexts(), error)) return false;

    if (!m_Stage.Initialize(game, error) || !m_Environment.Initialize(GetDefinition(), error)) return false;

    if (!m_StageMap.Build(GetDefinition(), m_UIManager.GetMinimapWorldRadius(), error)) return false;
#if defined(_DEBUG)
    m_MapObjectRevision = game.GetSceneDefinitionApplier().GetObjectRevision();
    m_MapSettingsRevision = game.GetSceneDefinitionApplier().GetSettingsRevision();
#endif

    // タイトル専用の曲から、ゲーム本体の共通 BGM へ切り替える。
    const std::string& backgroundMusic = game.GetSceneFlowData().BackgroundMusic;
    if (!game.PlayBackgroundMusic(backgroundMusic, error))
    {
        error = std::string("BGM を再生できませんでした。\n") + SceneFlowLoader::kPath +
            ".backgroundMusic: \"" + backgroundMusic + "\"\n" + error;
        return false;
    }
    ApplyAreaSettings();
    UpdateWeatherParticles();
    return true;
}

bool GameScene::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    return m_Stage.PreloadResources(cancelled, error) &&
        StageEnvironment::PreloadResources(GetDefinition(), cancelled, error);
}

// ===== 毎フレーム =====

void GameScene::UpdateUI(float realDeltaTime)
{
    // 前フレームの更新で確定したロック対象を UI の演出へ渡す。
    std::uint64_t lockOnTargetId = 0;
    if (const std::shared_ptr<PlayableCharacterBase> player = m_Stage.GetPlayer())
    {
        lockOnTargetId = player->GetLockOnTargetId();
    }
    m_UIManager.Update(realDeltaTime, lockOnTargetId);
}

void GameScene::Update(Game& game, float deltaTime)
{
    const bool wasStageGameplayActive = m_Stage.IsGameplayActive();
    if (m_SkipFade == SkipFade::None)
    {
        m_Stage.Update(game, deltaTime);
    }
    m_IsPresentationStartingThisFrame = wasStageGameplayActive && !m_Stage.IsGameplayActive();
    ApplyAreaSettings();
    if (wasStageGameplayActive && m_SkipFade == SkipFade::None)
    {
        UpdateWeatherParticles();
    }
    m_Environment.Update(deltaTime);
#if defined(_DEBUG)
    RebuildEditedMap(game);
#endif
    m_StageMap.Update();
    // 演出中も漸変は進める。
    UpdateLightingBlend(deltaTime);
}

void GameScene::UpdatePresentation(Game& game, float realDeltaTime)
{
    const bool isGameOver = m_Stage.IsGameOverActive();
    const bool isWaitingForConfirm = m_Stage.IsWaitingForConfirm();
    const bool isSkipTransitionActive = m_SkipFade != SkipFade::None;
    // 開始フレームは入力がまだ遊び用で、確認キーの押下状態を取得できない。
    if (!m_IsPresentationStartingThisFrame)
    {
        UpdateCutsceneSkip(game.GetSceneFlowData().CutsceneSkip, realDeltaTime);
    }
    m_Stage.UpdatePresentation(realDeltaTime);
    if (!m_Stage.IsCutscenePlaying())
    {
        ResetCutsceneSkipInput();
    }
    // 明け切ったフレームも、スキップの押下をリザルト操作へ引き継がない。
    if (m_IsPresentationStartingThisFrame || isSkipTransitionActive || m_SkipFade != SkipFade::None)
    {
        m_IsEndPromptInputArmed = false;
        return;
    }
    if (!isGameOver && !isWaitingForConfirm) return;

    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance();
    if (!input || !scenes) return;

    const bool isConfirmHeld = input->IsDown(InputAction::MenuConfirm);
    if (!m_IsEndPromptInputArmed)
    {
        m_IsEndPromptInputArmed = !isConfirmHeld;
        return;
    }

    if (isGameOver)
    {
        if (input->IsPressed(InputAction::MenuUp))
        {
            m_IsGameOverRetrySelected = true;
        }
        if (input->IsPressed(InputAction::MenuDown))
        {
            m_IsGameOverRetrySelected = false;
        }
    }
    if (!input->IsPressed(InputAction::MenuConfirm)) return;

    if (isGameOver && m_IsGameOverRetrySelected)
    {
        // 現在の配置と読み込み元を引き継ぎ、通常の切り替えで世界を作り直す。
        scenes->ChangeScene(std::make_unique<GameScene>(GetDefinition(), GetSourcePath()));
        return;
    }
    scenes->ChangeScene(SceneName::RESULT);
}

void GameScene::DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input)
{
    (void)input;
    m_ActionHints.clear();
    // 衝突・死亡・削除まで反映した現在のプレイヤーから、表示用の値だけを取得する。
    const std::shared_ptr<PlayableCharacterBase> player = m_Stage.GetPlayer();
    if (!player || !player->IsActive()) return;

    GameUIState state;
    state.IsVictoryVisible = m_Stage.IsVictoryActive();
    state.IsVictoryConfirmVisible = m_SkipFade == SkipFade::None && m_Stage.IsWaitingForConfirm();
    state.IsGameOverVisible = m_Stage.IsGameOverActive();
    state.IsGameOverRetrySelected = m_IsGameOverRetrySelected;
    state.Health = player->GetHealth();
    state.MaxHealth = player->GetMaxHealth();
    // スキップの暗転は場面切り替えと同じく、頭と尾をゆっくりにする。
    const float skipFade = m_SkipFadeAlpha * m_SkipFadeAlpha * (3.0f - 2.0f * m_SkipFadeAlpha);
    state.SkipFadeAlpha = std::max(skipFade, m_Stage.GetCutsceneOverlayAlpha());
    state.BannerName = m_Stage.GetCutsceneBannerName();
    state.BannerElapsed = m_Stage.GetCutsceneBannerElapsed();
    if (m_SkipFade == SkipFade::None && m_Stage.IsCutscenePlaying())
    {
        state.IsSkipAllowed = m_Stage.CanSkipCutscene();
        const float holdSeconds = game.GetSceneFlowData().CutsceneSkip.HoldSeconds;
        state.SkipHoldProgress = std::min(1.0f, m_SkipHoldSeconds / holdSeconds);
        state.SkipDeniedElapsed = m_SkipDeniedElapsed;
        if (m_IsSkipPromptShown)
        {
            state.SkipPromptElapsed = m_SkipPromptElapsed;
        }
    }
    if (IsGameplayActive())
    {
        state.Minimap = MakeMinimapState(*player, camera);
    }
    if (player->IsAlive())
    {
        state.IsJustEvadeMessageVisible = player->IsJustEvadeMessageVisible();
        if (IsGameplayActive())
        {
            state.LockOnPosition = player->GetLockOnTargetPosition();
            if (state.LockOnPosition.has_value())
            {
                state.LockOnTargetId = player->GetLockOnTargetId();
            }
            else
            {
                // 未ロックの時だけ、押した時に選ばれる候補を探す。
                state.LockOnCandidatePosition = player->GetLockOnCandidatePosition();
            }
            if (const std::optional<SpecialCooldown> cooldown = player->GetSpecialCooldown())
            {
                state.DroneCooldownPosition = cooldown->Position;
                state.DroneCooldownRemainingSeconds = cooldown->RemainingSeconds;
                state.DroneCooldownRemainingRatio = cooldown->RemainingRatio;
            }
            // 複数の敵が同時に予告しているときは、命中が最も近いものだけを出す。
            for (const EnemyManager::Entry& entry : game.GetEnemies().GetEntries())
            {
                const EnemyBase* enemy = entry.Enemy.get();
                if (enemy->IsDestroyRequested() || !enemy->IsActive()) continue;

                const std::optional<EnemyBase::CounterWarning> warning = enemy->GetCounterWarning();
                if (warning && (!state.CounterWarningPosition || warning->Progress > state.CounterWarningProgress))
                {
                    state.CounterWarningPosition = warning->Position;
                    state.CounterWarningProgress = warning->Progress;
                    state.CounterWarningKind = warning->Type;
                }
            }
        }
        if (IsGameplayActive() && !game.IsPaused())
        {
            player->GetActionHints(m_ActionHints);
        }
    }
    state.ActionHints = m_ActionHints;
#if defined(_DEBUG)
    if (game.IsToolUIVisible())
    {
        m_HUDEditor.Draw(m_UIManager, game.GetUiTexts(), camera, state);
    }
#endif
    if (game.IsHudVisible())
    {
        m_UIManager.Draw(renderer, camera, game.GetGamepadIcons(), game.GetUiTexts(), state);
    }
}

// ===== 細部 =====

std::optional<MinimapUIState> GameScene::MakeMinimapState(const PlayableCharacterBase& player, const Camera& camera) const
{
    const StageAreaDefinition* area = m_Stage.GetCurrentArea();
    const StageMap::Image* map = m_StageMap.FindImage(area);
    if (!map) return std::nullopt;

    const Vector3 position = player.GetWorldPosition();
    const Vector3 forward = Vector3::TransformNormal(Vector3::Forward, player.GetWorldMatrix());
    MinimapUIState state;
    state.Map = map->View.Get();
    state.MapMin = map->Min;
    state.MapSize = map->Size;
    state.PlayerPosition = {position.x, position.z};
    state.PlayerForward = {forward.x, forward.z};
    state.PlayerForward.Normalize();
    state.ViewForward = state.PlayerForward;

    // 自由に見回せる区域では画面の向きを使う。向きの決まったカメラでは主役の正面のままにする。
    const SceneDefinition& definition = GetDefinition();
    const std::string& cameraId = (area && !area->CameraProfileId.empty()) ? area->CameraProfileId : definition.DefaultCameraProfileId;
    if (definition.CameraProfiles.at(cameraId).Mode == AreaCameraMode::Orbit)
    {
        const Vector3 sight = camera.GetTarget() - camera.GetPosition();
        const Vector2 direction(sight.x, sight.z);
        // 真上から見下ろしている間は水平の向きが決まらない。
        if (direction.LengthSquared() > 1.0e-6f)
        {
            direction.Normalize(state.ViewForward);
        }
    }
    return state;
}

#if defined(_DEBUG)
void GameScene::RebuildEditedMap(Game& game)
{
    // 編集で止めている間は配置が何度も変わるので、遊びへ戻ってから一度だけ描き直す。
    const SceneDefinitionApplier& applier = game.GetSceneDefinitionApplier();
    const bool isEdited = applier.GetObjectRevision() != m_MapObjectRevision || applier.GetSettingsRevision() != m_MapSettingsRevision;
    if (!isEdited || game.IsPaused()) return;

    m_MapObjectRevision = applier.GetObjectRevision();
    m_MapSettingsRevision = applier.GetSettingsRevision();
    std::string error;
    if (!m_StageMap.Build(GetDefinition(), m_UIManager.GetMinimapWorldRadius(), error))
    {
        OutputDebugStringA((error + "\n").c_str());
    }
}
#endif

void GameScene::UpdateWeatherParticles()
{
    if (const std::shared_ptr<PlayableCharacterBase> player = m_Stage.GetPlayer())
    {
        m_Environment.UpdateParticles(GetDefinition(), player->GetWorldPosition());
    }
}

void GameScene::ApplyAreaSettings()
{
    if (const std::optional<StageController::AreaRequest> request = m_Stage.TakeAreaRequest())
    {
        BlendLighting(request->Target, request->BlendSeconds);
        m_Environment.BlendTo(request->Environment, request->EnvironmentBlendSeconds);
        m_Environment.SetWeather(request->Weather, GetDefinition().Wind, request->EnvironmentBlendSeconds);
    }
}

void GameScene::UpdateCutsceneSkip(const CutsceneSkipSettings& settings, float deltaTime)
{
    switch (m_SkipFade)
    {
    case SkipFade::Out:
        m_SkipFadeAlpha = std::min(1.0f, m_SkipFadeAlpha + deltaTime / settings.FadeOutSeconds);
        m_Stage.SetCutsceneSkipFade(1.0f - m_SkipFadeAlpha);
        if (m_SkipFadeAlpha >= 1.0f)
        {
            m_Stage.SkipCutscene();
            m_SkipFade = SkipFade::Black;
            m_SkipBlackSeconds = 0.0f;
        }
        return;
    case SkipFade::Black:
        m_SkipBlackSeconds += deltaTime;
        if (m_SkipBlackSeconds >= settings.BlackSeconds)
        {
            m_SkipFade = SkipFade::In;
        }
        return;
    case SkipFade::In:
        m_SkipFadeAlpha = std::max(0.0f, m_SkipFadeAlpha - deltaTime / settings.FadeInSeconds);
        if (m_SkipFadeAlpha <= 0.0f)
        {
            m_SkipFade = SkipFade::None;
        }
        return;
    case SkipFade::None:
        break;
    }

    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    if (!m_Stage.IsCutscenePlaying() || !input)
    {
        ResetCutsceneSkipInput();
        return;
    }
    bool isAnyPressed = false;
    for (int action = static_cast<int>(InputAction::Pause); action < static_cast<int>(InputAction::Count); ++action)
    {
        isAnyPressed = isAnyPressed || input->IsPressed(static_cast<InputAction>(action));
    }
    if (isAnyPressed)
    {
        m_IsSkipPromptShown = true;
        m_SkipPromptElapsed = 0.0f;
    }
    else
    {
        m_SkipPromptElapsed += deltaTime;
    }
    if (m_SkipDeniedElapsed)
    {
        *m_SkipDeniedElapsed += deltaTime;
    }

    const bool isSkipHeld = input->IsDown(InputAction::CutsceneSkip);
    m_IsSkipInputArmed = m_IsSkipInputArmed || !isSkipHeld;
    if (!m_Stage.CanSkipCutscene())
    {
        m_SkipHoldSeconds = 0.0f;
        if (input->IsPressed(InputAction::CutsceneSkip))
        {
            m_SkipDeniedElapsed = 0.0f;
        }
        return;
    }
    if (!m_IsSkipInputArmed || !isSkipHeld)
    {
        m_SkipHoldSeconds = 0.0f;
        return;
    }
    // 押している間は提示を消さない。
    m_SkipPromptElapsed = 0.0f;
    m_SkipHoldSeconds += deltaTime;
    if (m_SkipHoldSeconds >= settings.HoldSeconds)
    {
        m_SkipFade = SkipFade::Out;
        m_SkipFadeAlpha = 0.0f;
    }
}

void GameScene::ResetCutsceneSkipInput()
{
    m_IsSkipInputArmed = false;
    m_SkipHoldSeconds = 0.0f;
    m_IsSkipPromptShown = false;
    m_SkipDeniedElapsed.reset();
}
