#include "Scene/Scenes/ResultScene.h"

#include "Core/Game.h"

#include "Input/InputActions.h"

#include "Scene/SceneManager.h"

bool ResultScene::Initialize(Game& game, std::string& error)
{
    return SceneBase::Initialize(game, error) && InitializeBackground(game.GetSceneFlowData().ResultTexture, error);
}

void ResultScene::Update(Game& game, float deltaTime)
{
    SceneBase::Update(game, deltaTime);
    if (const std::shared_ptr<InputActions> input = InputActions::GetInstance(); input && input->IsPressed(InputAction::StartGame))
    {
        if (const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance())
        {
            scenes->ChangeScene(SceneName::TitleShowcase);
        }
    }
}
