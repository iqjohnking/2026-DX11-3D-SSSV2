#pragma once

#include "SceneBase.h"

// ゲーム本編。テストモデルの所有権はこの場面の物件コレクションに渡す。
class GameScene final : public SceneBase
{
public:
    SceneName GetName() const override { return SceneName::GAME; }
    bool Initialize(std::string& error) override;
};
