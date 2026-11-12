#include "Scene/Stage/Flow/StageFlowController.h"

#include <utility>

#include <Windows.h>

#include "Audio/SoundManager.h"

#include "Camera/CameraManager.h"

#include "Input/InputActions.h"

#include "Object/Character/PlayableCharacterBase.h"
#include "Object/Trigger/GoalObject.h"

#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/Stage/Flow/VictorySettingsLoader.h"

bool StageFlowController::Initialize(std::weak_ptr<PlayableCharacterBase> player, std::string& error)
{
    m_VictorySound.Stop();
    m_Progress = Progress::Playing;
    m_Player = std::move(player);
    if (!VictorySettingsLoader::Load(m_VictorySettings, error)) return false;

    const std::shared_ptr<PlayableCharacterBase> character = m_Player.lock();
    if (!character || !character->CanBeginVictory(m_VictorySettings))
    {
        error = "assets/settings/victory.json.animation: the player cannot play this animation.";
        return false;
    }
    return true;
}

bool StageFlowController::ProcessConditions(const SceneDefinitionApplier& objects)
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
            BeginVictory();
            return true;
        }
    }
    return false;
}

void StageFlowController::BeginVictory()
{
    if (!IsGameplayActive()) return;

    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!player || !player->IsAlive() || !player->CanBeginVictory(m_VictorySettings) || !cameras) return;

    if (!cameras->BeginVictory(player->GetTransform().GetWorldMatrix(), m_VictorySettings.Camera) || !player->BeginVictory(m_VictorySettings))
    {
        OutputDebugStringA("Victory presentation could not be started.\n");
        return;
    }
    m_Progress = Progress::Victory;
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->SetBgmDucking(m_VictorySettings.BgmDucking);
        m_VictorySound.Play(m_VictorySettings.Sound);
    }
}

bool StageFlowController::UpdatePresentation(float realDeltaTime)
{
    // ゲームオーバーの選択は Scene が扱い、死亡したキャラクターの勝利更新は呼ばない。
    if (m_Progress == Progress::GameOver) return false;

    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    if (!player || IsGameplayActive()) return false;

    player->UpdateVictory(realDeltaTime);
    if (m_Progress == Progress::Victory)
    {
        if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance(); player->IsVictoryFinished() && cameras && cameras->IsVictoryFinished())
        {
            if (m_VictorySound.IsFinished())
            {
                m_Progress = Progress::WaitingForConfirm;
            }
        }
        // 切り替わったフレームの確認入力では演出を閉じない。
        return false;
    }
    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    return input && input->IsPressed(InputAction::MenuConfirm);
}
