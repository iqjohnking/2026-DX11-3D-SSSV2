#pragma once

#include "Scene/SceneBase.h"
#include "UI/Elements/BackgroundUI.h"

/// タイトル背景と、開始・終了の操作を担当する。
class StartMenuTitleScene final : public SceneBase
{
public:
    bool Initialize(Game& game, std::string& error) override;
    void Update(Game& game, float gameDeltaTime, float realDeltaTime) override;
    void DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input) override;
    SceneName GetName() const override { return SceneName::StartMenuTitle; }

private:
    BackgroundUI m_Background;
};
