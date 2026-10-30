#pragma once

#include "Scene/SceneBase.h"

// 結果背景を表示し、タイトルへ戻る操作を受け取る。
class ResultScene final : public SceneBase
{
public:
    bool Initialize(Game& game, std::string& error) override;
    void Update(Game& game, float deltaTime) override;
    SceneName GetName() const override { return SceneName::RESULT; }
};
