#pragma once

#include "Scene/SceneBase.h"
#include "Scene/Stage/GameplayStage.h"
#include "UI/HUD/GameUIManager.h"
#include <vector>
#if defined(_DEBUG)
#include "Tools/Editor/ImGui_CombatHUD.h"
#endif

// ステージと UI を持ち、ステージの終了要求を Scene の切り替えへつなぐ。
class GameScene final : public SceneBase
{
public:
    GameScene() = default;
    // Editor が検証した配置を受け取り、ファイルを変更せずに再構築する。
    GameScene(SceneDefinition definition, std::string sourcePath);
    SceneName GetName() const override { return SceneName::GAME; }
    std::optional<DirectX::SimpleMath::Color> GetBackgroundColor() const override { return GetDefinition().BackgroundColor; }
    const Texture* GetSkyboxTexture() const override
    {
        if (!GetDefinition().VisualEffects.IsSkyboxEnabled) return nullptr;
        return m_SkyboxTexture.get();
    }
    // 砂塵の流れた量は、場面の経過時間と関卡の風から決める。
    std::optional<DistanceFogSettings> GetDistanceFog() const override;
    std::optional<DustVeilSettings> GetDustVeil() const override;
    bool HasFootprintTerrain() const override;
    bool IsFootprintDrawingEnabled() const override { return GetDefinition().VisualEffects.IsFootprintsEnabled; }
    bool Initialize(Game& game, std::string& error) override;
    bool IsPreloadRequired() const override { return true; }
    bool PreloadResources(const std::atomic_bool& cancelled, std::string& error) override;
    void Update(Game& game, float deltaTime) override;
    void UpdateUI(float realDeltaTime) override;
    bool IsGameplayActive() const override { return m_Stage.IsGameplayActive(); }
    void UpdatePresentation(Game& game, float realDeltaTime) override;
    void DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input) override;
    const StageAreaDefinition* GetCurrentArea() const { return m_Stage.GetCurrentArea(); }
    const SceneDefinition& GetDefinition() const { return m_Stage.GetDefinition(); }
    const std::string& GetSourcePath() const { return m_Stage.GetSourcePath(); }

private:
    GameplayStage m_Stage;
    std::shared_ptr<const Texture> m_SkyboxTexture;
    GameUIManager m_UIManager;
#if defined(_DEBUG)
    ImGui_CombatHUD m_HUDEditor;
#endif
    // 当フレームの表示値。配列の領域だけを再利用し、UI へ渡す前に作り直す。
    std::vector<ActionHint> m_ActionHints;
    bool m_IsGameOverRetrySelected = true;
    // 演出中に押し続けていた確認入力は、いったん放すまで受け付けない。
    bool m_IsEndPromptInputArmed = false;
    float m_ResultHeldSeconds = 0.0f;
    // 遠景の砂塵が流れた量（ワールド単位の XZ）。ゲーム時間で進み、雑音の一周期ごとに巻き戻す。
    DirectX::SimpleMath::Vector2 m_DustOffset{};
    // 低空の紗幕の筋が風下へ流れた距離。雑音の一周期ごとに巻き戻す。
    float m_VeilTravel = 0.0f;
};
