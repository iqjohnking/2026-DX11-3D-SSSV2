#include "Scene/Stage/Flow/StageFlowController.h"

#include <utility>

#include <Windows.h>

#include "Audio/SoundManager.h"

#include "Camera/CameraManager.h"

#include "Object/Character/PlayableCharacterBase.h"
#include "Object/Trigger/GoalObject.h"

#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/Stage/Flow/VictorySettingsLoader.h"

// ===== 準備 =====

bool StageFlowController::Initialize(std::weak_ptr<PlayableCharacterBase> player, std::string& error)
{
    m_VictorySound.Stop();
    m_Progress = Progress::Playing;
    m_Player = std::move(player);
    if (!VictorySettingsLoader::Load(m_VictorySettings, error)) return false;

    const std::shared_ptr<PlayableCharacterBase> character = m_Player.lock();
    if (!character || !character->CanBeginVictory(m_VictorySettings.Animation))
    {
        error = "assets/settings/victory.json.animation: the player cannot play this animation.";
        return false;
    }
    return true;
}

// ===== 毎フレーム =====

void StageFlowController::UpdatePresentation(float realDeltaTime, const CutsceneBase* finishedCutscene)
{
    if (finishedCutscene == &m_VictoryCutscene)
    {
        m_Progress = Progress::WaitingForConfirm;
        return;
    }
    // 確認待ちの間も決めポーズの更新を続ける。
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
            BeginVictory(cutscenes);
            return true;
        }
    }
    return false;
}

void StageFlowController::BeginVictory(CutsceneSystem& cutscenes)
{
    if (!IsGameplayActive() || !cutscenes.Play(m_VictoryCutscene)) return;

    m_Progress = Progress::Victory;
}

bool StageFlowController::BeginVictoryPresentation()
{
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    if (!player || !player->IsAlive() || !player->CanBeginVictory(m_VictorySettings.Animation) || !cameras) return false;

    if (!cameras->BeginVictory(player->GetTransform().GetWorldMatrix(), m_VictorySettings.Camera))
    {
        OutputDebugStringA("Victory presentation could not be started: camera failed.\n");
        return false;
    }
    if (!player->BeginVictory(m_VictorySettings.Animation))
    {
        // カメラだけ勝利側に残ると操作に戻れないため、遊び用の追従へ戻す。
        cameras->CancelVictory();
        OutputDebugStringA("Victory presentation could not be started: player animation failed.\n");
        return false;
    }
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->SetBgmDucking(m_VictorySettings.BgmDucking);
        m_VictorySound.Play(m_VictorySettings.Sound);
    }
    return true;
}

bool StageFlowController::UpdateVictoryPresentation(float realDeltaTime)
{
    // プレイヤーが失われた場合は確認待ちへ進め、演出に留まらない。
    const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock();
    if (!player) return true;

    player->UpdateVictory(realDeltaTime);
    // 勝利音の長さは待たない。音は確認待ちの間も鳴り終わるまで続く。
    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
    return player->IsVictoryFinished() && cameras && cameras->IsVictoryFinished();
}

// カメラと決めポーズを最後の状態にし、暗転で消した勝利音を止める。
void StageFlowController::SkipVictoryPresentation()
{
    m_VictorySound.Stop();
    if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
    {
        cameras->FinishVictory();
    }
    if (const std::shared_ptr<PlayableCharacterBase> player = m_Player.lock())
    {
        player->FinishVictory();
    }
}
