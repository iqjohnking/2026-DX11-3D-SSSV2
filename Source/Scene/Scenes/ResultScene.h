#pragma once

#include "Scene/SceneBase.h"
#include "UI/Elements/BackgroundUI.h"

/// 結果背景を表示し、タイトルへ戻る操作を受け取る。
class ResultScene final : public SceneBase
{
public:
    bool Initialize(Game& game, std::string& error) override;
    void Update(Game& game, float gameDeltaTime, float realDeltaTime) override;
    void DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input) override;
    SceneName GetName() const override { return SceneName::RESULT; }

private:
    BackgroundUI m_Background;
};
