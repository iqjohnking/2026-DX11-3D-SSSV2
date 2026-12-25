#include "Scene/Scenes/ResultScene.h"

#include "Core/Game.h"

#include "Input/InputActions.h"

#include "Scene/SceneManager.h"
#include "UI/Elements/GamepadIcons.h"

// ===== 準備 =====

bool ResultScene::Initialize(Game& game, std::string& error)
{
    const SceneFlowData& flow = game.GetSceneFlowData();
    return SceneBase::Initialize(game, error) && m_Background.Initialize(flow.ResultTexture, error);
}

// ===== 毎フレーム =====

void ResultScene::Update(Game& game, float gameDeltaTime, float realDeltaTime)
{
    SceneBase::Update(game, gameDeltaTime, realDeltaTime);
    if (const std::shared_ptr<InputActions> input = InputActions::GetInstance(); input && input->IsPressed(InputAction::MenuConfirm))
    {
        if (const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance())
        {
            scenes->ChangeScene(SceneName::Title);
        }
    }
}

void ResultScene::DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input)
{
    (void)camera;
    (void)input;
    m_Background.Draw(renderer);
    game.GetGamepadIcons().DrawInputScreenPrompt(renderer, game.GetUiTexts(), UiTextId::PromptReturnToTitle);
}
