#pragma once

#include "SceneBase.h"

// ゲーム本編。地形を配置し、所有権をこの場面の物件コレクションへ渡す。
class GameScene final : public SceneBase
{
public:
    SceneName GetName() const override { return SceneName::GAME; }
    bool Initialize(std::string& error) override;
};
