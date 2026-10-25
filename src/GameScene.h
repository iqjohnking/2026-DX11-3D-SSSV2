#pragma once

#include "SceneBase.h"
#include "StageAreaController.h"
#include "GameUIManager.h"
#include "VictorySettings.h"
#include <memory>
#include <vector>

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
    bool RequiresPreload() const override { return true; }
    bool PreloadResources(const std::atomic_bool& cancelled, std::string& error) override;
    // プレイヤーの現在位置から、Area の操作・カメラ・光源設定を更新する。
    void Update(Game& game, float deltaTime) override;
    bool IsGameplayActive() const override { return m_Progress == Progress::Playing; }
    void UpdatePresentation(Game& game, float realDeltaTime) override;
    void DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input) override;
    const StageAreaDefinition* GetCurrentArea() const;
    const SceneDefinition& GetDefinition() const;
    const std::string& GetSourcePath() const { return m_SourcePath; }

private:
    enum class Progress { Playing, Victory, WaitingForConfirm };
    Progress m_Progress = Progress::Playing;
    VictorySettings m_VictorySettings;
    void BeginVictory();
    SceneDefinition m_Definition;
    std::string m_SourcePath = "assets/stage/v2_test.json";
    bool m_LoadFromFile = true;
    SceneDefinitionApplier* m_DefinitionApplier = nullptr;
#if defined(_DEBUG)
    std::uint64_t m_AppliedSettingsRevision = 0;
#endif
    StageAreaController m_AreaController;
    std::weak_ptr<PlayableCharacterBase> m_Player;
    GameUIManager m_UIManager;
    // 当フレームの表示値。配列の領域だけを再利用し、UI へ渡す前に作り直す。
    std::vector<ActionHint> m_ActionHints;
    void ApplyPlayerAreaSettings(Game& game);
};
