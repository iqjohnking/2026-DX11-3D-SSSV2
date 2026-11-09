#include "Scene/Scenes/GameScene.h"

#include <utility>

#include "Core/Game.h"

#include "Object/Character/PlayableCharacterBase.h"

#include "Scene/SceneManager.h"

GameScene::GameScene(SceneDefinition definition, std::string sourcePath)
    : m_Stage(std::move(definition), std::move(sourcePath))
{
}

bool GameScene::Initialize(Game& game, std::string& error)
{
    if (!SceneBase::Initialize(game, error) || !m_UIManager.Initialize(error)) return false;

    const AreaLightingSettings* lighting = m_Stage.Initialize(game, error);
    if (!lighting) return false;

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

void GameScene::Update(Game& game, float deltaTime)
{
    (void)deltaTime;
    if (const AreaLightingSettings* lighting = m_Stage.Update(game))
    {
        ApplyAreaLightingSettings(*lighting);
    }
}

void GameScene::UpdatePresentation(Game& game, float realDeltaTime)
{
    (void)game;
    if (!m_Stage.UpdatePresentation(realDeltaTime)) return;

    if (const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance())
    {
        scenes->ChangeScene(SceneName::RESULT);
    }
}

void GameScene::DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input)
{
    m_ActionHints.clear();
    // 衝突・死亡・削除まで反映した現在のプレイヤーから、表示用の値だけを取得する。
    const std::shared_ptr<PlayableCharacterBase> player = m_Stage.GetPlayer();
    if (!player || !player->IsActive()) return;

    const StageFlowController& flow = m_Stage.GetFlowController();
    GameUIState state;
    state.IsVictoryVisible = flow.IsVictoryActive();
    state.IsVictoryConfirmVisible = flow.IsWaitingForConfirm();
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
        }
        if (IsGameplayActive() && !game.IsPaused())
        {
            player->GetActionHints(m_ActionHints);
        }
    }
    state.ActionHints = m_ActionHints;
    m_UIManager.Draw(renderer, camera, input, state);
}
