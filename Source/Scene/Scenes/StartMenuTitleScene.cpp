#include "Scene/Scenes/StartMenuTitleScene.h"

#include "Core/Game.h"

#include "Input/InputActions.h"

#include "Scene/SceneFlow/SceneFlowLoader.h"
#include "Scene/SceneManager.h"
#include "UI/Elements/GamepadIcons.h"

// ===== 準備 =====

bool StartMenuTitleScene::Initialize(Game& game, std::string& error)
{
    const SceneFlowData& flow = game.GetSceneFlowData();
    if (!SceneBase::Initialize(game, error) || !m_Background.Initialize(flow.TitleTexture, error)) return false;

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

void StartMenuTitleScene::Update(Game& game, float gameDeltaTime, float realDeltaTime)
{
    SceneBase::Update(game, gameDeltaTime, realDeltaTime);
    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    if (!input) return;

    if (input->IsPressed(InputAction::Quit))
    {
        game.RequestExit();
        return;
    }
    if (input->IsPressed(InputAction::MenuConfirm))
    {
        if (const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance())
        {
            scenes->ChangeScene(SceneName::GAME);
        }
    }
}

void StartMenuTitleScene::DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input)
{
    (void)camera;
    (void)input;
    m_Background.Draw(renderer);
    game.GetGamepadIcons().DrawInputScreenPrompt(renderer, game.GetUiTexts(), UiTextId::PromptStart);
}
