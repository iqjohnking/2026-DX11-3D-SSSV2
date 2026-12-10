#include "Scene/Scenes/LegacyTitleScene.h"

#include "Core/Game.h"

#include "Input/InputActions.h"

#include "Scene/SceneFlow/SceneFlowLoader.h"
#include "Scene/SceneManager.h"
#include "UI/Elements/GamepadIcons.h"

// ===== 準備 =====

bool LegacyTitleScene::Initialize(Game& game, std::string& error)
{
    const SceneFlowData& flow = game.GetSceneFlowData();
    if (!SceneBase::Initialize(game, error) || !InitializeBackground(flow.TitleTexture, true, error)) return false;

    const std::string& backgroundMusic = game.GetSceneFlowData().BackgroundMusic;
    if (!game.PlayBackgroundMusic(backgroundMusic, error))
    {
        error = std::string("BGM を再生できませんでした。\n") + SceneFlowLoader::kPath +
            ".backgroundMusic: \"" + backgroundMusic + "\"\n" + error;
        return false;
    }
    return true;
}

// ===== 毎フレーム =====

void LegacyTitleScene::Update(Game& game, float deltaTime)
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

void LegacyTitleScene::DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input)
{
    (void)camera;
    (void)input;
    game.GetGamepadIcons().DrawInputScreenPrompt(renderer, game.GetUiTexts(), UiTextId::PromptStart);
}
