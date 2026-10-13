#pragma once

#include "SceneBase.h"

// ゲーム本編。地形とキャラクターを配置し、Game の物件管理へ登録する。
class GameScene final : public SceneBase
{
public:
    SceneName GetName() const override { return SceneName::GAME; }
    bool Initialize(Game& game, std::string& error) override;
};
