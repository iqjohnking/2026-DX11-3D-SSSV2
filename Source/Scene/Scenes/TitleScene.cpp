#include "Scene/Scenes/TitleScene.h"

#include "Audio/SoundManager.h"

#include "Core/Game.h"

#include "Input/InputActions.h"

#include "Scene/SceneManager.h"

bool TitleScene::Initialize(Game& game, std::string& error)
{
    if (!SceneBase::Initialize(game, error) || !InitializeBackground(game.GetSceneFlowData().TitleTexture, error)) return false;

    const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance();
    if (!sounds || !sounds->Play(game.GetSceneFlowData().BackgroundMusic))
    {
        error = "Title background music could not be started.";
        return false;
    }
    return true;
}

void TitleScene::Update(Game& game, float deltaTime)
{
    SceneBase::Update(game, deltaTime);
    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    if (!input) return;

    if (input->IsPressed(InputAction::Quit))
    {
        game.RequestExit();
        return;
    }
    if (input->IsPressed(InputAction::StartGame))
    {
        if (const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance())
        {
            scenes->ChangeScene(SceneName::GAME);
        }
    }
}
