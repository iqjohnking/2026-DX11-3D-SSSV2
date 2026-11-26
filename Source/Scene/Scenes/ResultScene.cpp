#include "Scene/Scenes/ResultScene.h"

#include "Core/Game.h"

#include "Input/InputActions.h"

#include "Scene/SceneManager.h"
#include "UI/Elements/GamepadIcons.h"

bool ResultScene::Initialize(Game& game, std::string& error)
{
    const SceneFlowData& flow = game.GetSceneFlowData();
    return SceneBase::Initialize(game, error) && InitializeBackground(flow.ResultTexture, flow.ResultArtworkHeightRatio, true, error);
}

void ResultScene::DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input)
{
    (void)camera;
    (void)input;
    game.GetGamepadIcons().DrawScreenPrompt(renderer, {game.GetUiTexts().GetText(UiTextId::PauseReturnToTitle), GamepadControl::Plus});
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
