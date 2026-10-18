#pragma once

#include "SceneBase.h"
#include "StageAreaController.h"
#include <memory>

class PlayableCharacterBase;

// ゲーム本編。地形とキャラクターを配置し、Game の物件管理へ登録する。
class GameScene final : public SceneBase
{
public:
    SceneName GetName() const override { return SceneName::GAME; }
    bool Initialize(Game& game, std::string& error) override;
    void Update(Game& game, float deltaTime) override;

private:
    SceneDefinition m_Definition;
    StageAreaController m_AreaController;
    std::weak_ptr<PlayableCharacterBase> m_Player;
    void ApplyPlayerAreaSettings(Game& game);
};
