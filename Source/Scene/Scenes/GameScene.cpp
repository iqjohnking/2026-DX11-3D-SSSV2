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
#if defined(_DEBUG)
#include "Tools/Editor/ImGui_CombatHUD.h"
#endif

using DirectX::SimpleMath::Vector2;
using DirectX::SimpleMath::Vector3;

// ===== 準備 =====

GameScene::GameScene(SceneDefinition definition, std::string sourcePath)
    : m_Stage(std::move(definition), std::move(sourcePath))
{
}

#if defined(_DEBUG)
bool GameScene::PreviewCutscene(const CutsceneDefinition& definition)
{
    const auto scenes = SceneManager::GetInstance();
    if (!scenes || scenes->IsChangePending() || !CanPreviewCutscene()) return false;
    // 消えた敵や勝利ポーズを持ち越さないよう、編集済みの配置から毎回作り直す。
    auto next = std::make_unique<GameScene>(GetDefinition(), GetSourcePath());
    next->m_Preview = definition;
    next->m_Stage.OmitIntro();
    scenes->ChangeScene(std::move(next));
    return true;
}
#endif

bool GameScene::Initialize(Game& game, std::string& error)
{
    if (!SceneBase::Initialize(game, error) || !m_UIManager.Initialize(game.GetUiTexts(), error)) return false;
#if defined(_DEBUG)
    // 小地図も HUD の設定を使うので、作る前に編集稿を反映する。
    ImGui_CombatHUD::BeginScene(m_UIManager, game.GetUiTexts());
#endif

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
#if defined(_DEBUG)
    if (m_Preview && !m_Stage.PreviewCutscene(*m_Preview))
    {
        OutputDebugStringA("Could not start cutscene preview.\n");
        auto next = std::make_unique<GameScene>(GetDefinition(), GetSourcePath());
        next->m_Stage.OmitIntro();
        next->m_PreviewError = m_Stage.TakePlaybackError();
        if (next->m_PreviewError.empty())
        {
            next->m_PreviewError = "Could not start " + m_Preview->Id + ". Check actor availability and animation settings.";
        }
        if (const auto scenes = SceneManager::GetInstance())
        {
            scenes->ChangeScene(std::move(next));
        }
    }
#endif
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

void GameScene::Update(Game& game, float gameDeltaTime, float realDeltaTime)
{
    const bool wasStageGameplayActive = m_Stage.IsGameplayActive();
    if (!m_Stage.GetCutsceneSkip().IsFading())
    {
        m_Stage.Update(game, gameDeltaTime, realDeltaTime);
    }
    m_IsPresentationStartingThisFrame = wasStageGameplayActive && !m_Stage.IsGameplayActive();
    ApplyAreaSettings();
    if (wasStageGameplayActive && !m_Stage.GetCutsceneSkip().IsFading())
    {
        UpdateWeatherParticles();
    }
    // 演出中と編集停止中は、従来どおり実時間で環境と照明を切り替える。
    const float environmentDeltaTime = (IsGameplayActive() && !game.IsPaused()) ? gameDeltaTime : realDeltaTime;
    m_Environment.Update(environmentDeltaTime);
#if defined(_DEBUG)
    RebuildEditedMap(game);
#endif
    m_StageMap.Update();
    // 演出中も漸変は進める。
    UpdateLightingBlend(environmentDeltaTime);
}

void GameScene::UpdatePresentation(Game& game, float realDeltaTime)
{
    const bool isGameOver = m_Stage.IsGameOverActive();
    const bool isWaitingForConfirm = m_Stage.IsWaitingForConfirm();
    const bool wasSkipFading = m_Stage.GetCutsceneSkip().IsFading();
    // 開始フレームは入力がまだ遊び用で、確認キーの押下状態を取得できない。
    if (!m_IsPresentationStartingThisFrame)
    {
        m_Stage.UpdateCutsceneSkip(game.GetSceneFlowData().CutsceneSkip, realDeltaTime);
    }
    m_Stage.UpdatePresentation(realDeltaTime);
#if defined(_DEBUG)
    if (m_Preview && !m_Stage.IsCutscenePlaying() && !m_Stage.GetCutsceneSkip().IsFading())
    {
        if (const auto scenes = SceneManager::GetInstance())
        {
            if (scenes->IsChangePending()) return;
            auto next = std::make_unique<GameScene>(GetDefinition(), GetSourcePath());
            next->m_Stage.OmitIntro();
            next->m_PreviewError = m_Stage.TakePlaybackError();
            scenes->ChangeScene(std::move(next));
        }
        return;
    }
#endif
    // 明け切ったフレームも、スキップの押下をリザルト操作へ引き継がない。
    if (m_IsPresentationStartingThisFrame || wasSkipFading || m_Stage.GetCutsceneSkip().IsFading())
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

    const CutsceneSkipController& skip = m_Stage.GetCutsceneSkip();
    GameUIState state;
    state.IsHudHidden = m_Stage.IsVictoryActive();
    state.IsVictoryVisible = m_Stage.IsVictoryTextVisible();
    state.IsVictoryConfirmVisible = !skip.IsFading() && m_Stage.IsWaitingForConfirm();
    state.IsGameOverVisible = m_Stage.IsGameOverActive();
    state.IsGameOverRetrySelected = m_IsGameOverRetrySelected;
    state.Health = player->GetHealth();
    state.MaxHealth = player->GetMaxHealth();
    state.SkipFadeAlpha = std::max(skip.GetFadeAlpha(), m_Stage.GetCutsceneOverlayAlpha());
    state.BannerName = m_Stage.GetCutsceneBannerName();
    state.BannerElapsed = m_Stage.GetCutsceneBannerElapsed();
    if (!skip.IsFading() && m_Stage.IsCutscenePlaying())
    {
        state.IsSkipAllowed = m_Stage.CanSkipCutscene();
        state.SkipHoldProgress = skip.GetHoldProgress(game.GetSceneFlowData().CutsceneSkip);
        state.SkipDeniedElapsed = skip.GetDeniedElapsed();
        state.SkipPromptElapsed = skip.GetPromptElapsed();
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
        ImGui_CombatHUD::Draw(m_UIManager, game.GetUiTexts(), camera, state);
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
