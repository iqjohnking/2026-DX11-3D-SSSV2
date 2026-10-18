#pragma once

#include "SceneBase.h"
#include "StageAreaController.h"
#include <memory>

class PlayableCharacterBase;
class SceneDefinitionApplier;

// ゲーム本編。地形とキャラクターを配置し、Game の物件管理へ登録する。
class GameScene final : public SceneBase
{
public:
    GameScene() = default;
    // Editor が検証した配置を受け取り、ファイルを変更せずに再構築する。
    GameScene(SceneDefinition definition, std::string sourcePath);
    SceneName GetName() const override { return SceneName::GAME; }
    // 配置から物件を作り、初期カメラと出生位置の Area 設定を適用する。
    bool Initialize(Game& game, std::string& error) override;
    // プレイヤーの現在位置から、Area の操作・カメラ・光源設定を更新する。
    void Update(Game& game, float deltaTime) override;
    const StageAreaDefinition* GetCurrentArea() const;
    const SceneDefinition& GetDefinition() const;
    const std::string& GetSourcePath() const { return m_SourcePath; }

private:
    SceneDefinition m_Definition;
    std::string m_SourcePath = "assets/stage/v2_test.json";
    bool m_LoadFromFile = true;
    SceneDefinitionApplier* m_DefinitionApplier = nullptr;
#if defined(_DEBUG)
    std::uint64_t m_AppliedSettingsRevision = 0;
#endif
    StageAreaController m_AreaController;
    std::weak_ptr<PlayableCharacterBase> m_Player;
    void ApplyPlayerAreaSettings(Game& game);
};
