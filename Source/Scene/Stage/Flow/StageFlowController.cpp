#include "Scene/Stage/Flow/StageFlowController.h"

#include <utility>

#include "Cutscene/CutsceneLoader.h"
#include "Cutscene/CutsceneSystem.h"

#include "Object/Character/PlayableCharacterBase.h"
#include "Object/Character/VictoryAnimationSettings.h"
#include "Object/Trigger/GoalObject.h"

#include "Scene/Definition/SceneDefinitionApplier.h"

// ===== 準備 =====

bool StageFlowController::Initialize(std::weak_ptr<PlayableCharacterBase> player, std::string& error)
{
    m_Progress = Progress::Playing;
    m_Player = std::move(player);
    if (!CutsceneLoader::Load("victory", m_Victory, error)) return false;

    const std::shared_ptr<PlayableCharacterBase> character = m_Player.lock();
    if (!character)
    {
        error = "StageFlowController: the stage has no player.";
        return false;
    }
    for (const CutsceneEvent& event : m_Victory.Events)
    {
        if (event.Type == CutsceneEvent::Kind::PlayerVictory && !character->CanBeginVictory({event.Name, event.Value, event.Speed}))
        {
            error = "assets/cutscene/victory.json.events: the player cannot play animation " + event.Name + ".";
            return false;
        }
    }
    return true;
}

// ===== 毎フレーム =====

void StageFlowController::UpdatePresentation(float realDeltaTime, const CutsceneSystem& cutscenes)
{
    if (m_Progress == Progress::Victory && !cutscenes.IsPlaying())
    {
        m_Progress = Progress::WaitingForConfirm;
        return;
    }
    // 確認待ちの間は世界が止まるので、決めポーズの更新だけ続ける。
    if (!IsWaitingForConfirm()) return;

    if (const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock())
    {
        player->UpdateVictory(realDeltaTime);
    }
}

// ===== 細部 =====

bool StageFlowController::ProcessConditions(const SceneDefinitionApplier& objects, CutsceneSystem& cutscenes)
{
    if (!IsGameplayActive()) return false;

    if (const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock(); player && player->GetHealth() <= 0)
    {
        if (!player->IsDeathPresentationFinished()) return false;

        m_Progress = Progress::GameOver;
        return true;
    }
    for (const SceneObjectDefinition& definition : objects.GetAppliedDefinition().Objects)
    {
        if (definition.Type != SceneObjectType::Goal)
        {
            continue;
        }
        const std::shared_ptr<GoalObject> goal = std::dynamic_pointer_cast<GoalObject>(objects.FindObject(definition.Id));
        if (goal && goal->IsPlayerTouching())
        {
            const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
            if (!player || !player->IsAlive() || !cutscenes.Play(m_Victory)) return false;

            m_Progress = Progress::Victory;
            return true;
        }
    }
    return false;
}
