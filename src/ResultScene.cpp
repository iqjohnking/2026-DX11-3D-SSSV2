#include "ResultScene.h"

#include "Game.h"
#include "InputActions.h"
#include "SceneManager.h"

bool ResultScene::Initialize(Game& game, std::string& error)
{
    return SceneBase::Initialize(game, error) && InitializeBackground(game.GetSceneFlowData().ResultTexture, error);
}

void ResultScene::Update(Game& game, float deltaTime)
{
    SceneBase::Update(game, deltaTime);
    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    if (input && input->IsPressed(InputAction::Pause))
    {
        const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance();
        if (scenes) scenes->ChangeScene(SceneName::TITLE);
    }
}
