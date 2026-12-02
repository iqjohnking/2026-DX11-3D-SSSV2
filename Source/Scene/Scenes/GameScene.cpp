#include "Scene/Scenes/GameScene.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Core/Game.h"

#include "Input/InputActions.h"

#include "Object/Character/EnemyBase.h"
#include "Object/Character/PlayableCharacterBase.h"
#include "Object/ObjectManager.h"

#include "Graphics/Material/Texture.h"
#include "Resource/ResourceManager.h"
#include "Scene/Flow/SceneFlowLoader.h"
#include "Scene/SceneManager.h"

GameScene::GameScene(SceneDefinition definition, std::string sourcePath)
    : m_Stage(std::move(definition), std::move(sourcePath))
{
}

bool GameScene::Initialize(Game& game, std::string& error)
{
    if (!SceneBase::Initialize(game, error) || !m_UIManager.Initialize(game.GetUiTexts(), error)) return false;

    const AreaLightingSettings* lighting = m_Stage.Initialize(game, error);
    if (!lighting) return false;

    const std::string& skyboxPath = GetDefinition().SkyboxTexture;
    if (!skyboxPath.empty())
    {
        const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
        if (!resources)
        {
            error = "ResourceManager is unavailable.";
            return false;
        }
        const std::shared_ptr<const Texture> texture = resources->LoadTexture(skyboxPath, error);
        if (!texture) return false;

        ID3D11ShaderResourceView* view = texture->GetShaderResourceView();
        if (!view)
        {
            error = "skyboxTexture has no shader resource view: " + skyboxPath;
            return false;
        }
        D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
        view->GetDesc(&desc);
        if (desc.ViewDimension != D3D11_SRV_DIMENSION_TEXTURECUBE)
        {
            error = "skyboxTexture must be a cubemap: " + skyboxPath;
            return false;
        }
        m_SkyboxTexture = texture;
    }

    // タイトル専用の曲から、ゲーム本体の共通 BGM へ切り替える。
    const std::string& backgroundMusic = game.GetSceneFlowData().BackgroundMusic;
    if (!game.PlayBackgroundMusic(backgroundMusic, error))
    {
        error = std::string("BGM を再生できませんでした。\n") + SceneFlowLoader::kPath +
            ".backgroundMusic: \"" + backgroundMusic + "\"\n" + error;
        return false;
    }
    ApplyAreaLightingSettings(*lighting);
    return true;
}

bool GameScene::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    return m_Stage.PreloadResources(cancelled, error);
}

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

std::optional<DistanceFogSettings> GameScene::GetDistanceFog() const
{
    const SceneDefinition& definition = GetDefinition();
    if (!definition.VisualEffects.IsDistanceFogEnabled) return std::nullopt;

    std::optional<DistanceFogSettings> fog = definition.DistanceFog;
    if (fog)
    {
        fog->DustOffset = m_DustOffset;
        if (!definition.VisualEffects.IsFogDustEnabled)
        {
            fog->DustStrength = 0.0f;
        }
    }
    return fog;
}

// 足跡は terrainBlend を持つ地面の shader だけが描く。
bool GameScene::HasFootprintTerrain() const
{
    const std::vector<SceneObjectDefinition>& objects = GetDefinition().Objects;
    return std::any_of(objects.begin(), objects.end(),
        [](const SceneObjectDefinition& object) { return object.IsActive && object.TerrainBlend.has_value(); });
}

std::optional<DustVeilSettings> GameScene::GetDustVeil() const
{
    const SceneDefinition& definition = GetDefinition();
    if (!definition.VisualEffects.IsDustVeilEnabled) return std::nullopt;

    std::optional<DustVeilSettings> veil = definition.DustVeil;
    const std::optional<StageWindSettings>& wind = GetDefinition().Wind;
    if (veil && wind)
    {
        const float radians = DirectX::XMConvertToRadians(wind->DirectionDegrees);
        veil->WindDirection = DirectX::SimpleMath::Vector2(std::cos(radians), std::sin(radians));
        veil->Travel = m_VeilTravel;
    }
    return veil;
}

void GameScene::Update(Game& game, float deltaTime)
{
    if (const std::optional<DustVeilSettings>& veil = GetDefinition().DustVeil; veil && veil->StreakScale > 0.0f)
    {
        // 筋の模様は風の向きに一周期ごとに同じなので、巻き戻しても見た目は飛ばない。
        m_VeilTravel = std::fmod(m_VeilTravel + veil->Speed * deltaTime, DistanceFogSettings::kDustNoisePeriod / veil->StreakScale);
    }
    // 風下へ流し、雑音の一周期分で巻き戻す。模様は周期ごとに同じなので、巻き戻しても見た目は飛ばない。
    const std::optional<DistanceFogSettings>& fog = GetDefinition().DistanceFog;
    const std::optional<StageWindSettings>& wind = GetDefinition().Wind;
    if (fog && fog->DustStrength > 0.0f && fog->DustScale > 0.0f && wind)
    {
        const float radians = DirectX::XMConvertToRadians(wind->DirectionDegrees);
        m_DustOffset += DirectX::SimpleMath::Vector2(std::cos(radians), std::sin(radians)) * (fog->DustSpeed * deltaTime);
        const float period = DistanceFogSettings::kDustNoisePeriod / fog->DustScale;
        m_DustOffset.x = std::fmod(m_DustOffset.x, period);
        m_DustOffset.y = std::fmod(m_DustOffset.y, period);
    }
    if (const AreaLightingSettings* lighting = m_Stage.Update(game))
    {
        ApplyAreaLightingSettings(*lighting);
    }
}

void GameScene::UpdatePresentation(Game& game, float realDeltaTime)
{
    const StageFlowController& flow = m_Stage.GetFlowController();
    const bool isGameOver = flow.IsGameOverActive();
    const bool isWaitingForConfirm = flow.IsWaitingForConfirm();
    m_Stage.UpdatePresentation(realDeltaTime);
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
        if (m_IsGameOverRetrySelected)
        {
            m_ResultHeldSeconds = 0.0f;
            if (input->IsPressed(InputAction::MenuConfirm))
            {
                // 現在の配置と読み込み元を引き継ぎ、通常の切り替えで世界を作り直す。
                scenes->ChangeScene(std::make_unique<GameScene>(GetDefinition(), GetSourcePath()));
            }
            return;
        }
    }

    if (!isConfirmHeld)
    {
        m_ResultHeldSeconds = 0.0f;
        return;
    }
    // リトライ側で押し始めた入力は、リザルトの長押しに引き継がない。
    if (m_ResultHeldSeconds <= 0.0f && !input->IsPressed(InputAction::MenuConfirm)) return;

    m_ResultHeldSeconds += realDeltaTime;
    if (m_ResultHeldSeconds >= game.GetSceneFlowData().ResultHoldSeconds)
    {
        scenes->ChangeScene(SceneName::RESULT);
    }
}

void GameScene::DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input)
{
    (void)input;
    m_ActionHints.clear();
    // 衝突・死亡・削除まで反映した現在のプレイヤーから、表示用の値だけを取得する。
    const std::shared_ptr<PlayableCharacterBase> player = m_Stage.GetPlayer();
    if (!player || !player->IsActive()) return;

    const StageFlowController& flow = m_Stage.GetFlowController();
    GameUIState state;
    state.IsVictoryVisible = flow.IsVictoryActive();
    state.IsVictoryConfirmVisible = flow.IsWaitingForConfirm();
    state.IsGameOverVisible = flow.IsGameOverActive();
    state.IsGameOverRetrySelected = m_IsGameOverRetrySelected;
    state.Health = player->GetHealth();
    state.MaxHealth = player->GetMaxHealth();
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
            // 複数の敵が同時に予告しているときは、命中が最も近いものだけを出す。
            for (const std::shared_ptr<ObjectBase>& object : game.GetObjectManager().GetObjects())
            {
                const EnemyBase* enemy = dynamic_cast<const EnemyBase*>(object.get());
                if (!enemy || !enemy->IsActive()) continue;

                const std::optional<EnemyBase::MeleeWarning> warning = enemy->GetMeleeWarning();
                if (warning && (!state.MeleeWarningPosition || warning->Progress > state.MeleeWarningProgress))
                {
                    state.MeleeWarningPosition = warning->Position;
                    state.MeleeWarningProgress = warning->Progress;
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
    m_UIManager.Draw(renderer, camera, game.GetGamepadIcons(), game.GetUiTexts(), state);
}
