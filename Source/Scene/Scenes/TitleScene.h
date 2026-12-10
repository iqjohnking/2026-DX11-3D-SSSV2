#pragma once

#include "Cutscene/CutsceneSystem.h"
#include "Scene/SceneBase.h"
#include "Scene/Definition/SceneDefinition.h"
#include "Scene/Stage/StageEnvironment.h"
#include "UI/Title/TitleShowcaseUIManager.h"

class SceneDefinitionApplier;

/// 遊びとは別の関卡ファイルを置き、鏡頭の切り替えを演出として繰り返し流すタイトル。
/// 空・霧・天気は関卡と同じ StageEnvironment で描く。勝敗や区画の切り替えはない。
class TitleScene final : public SceneBase
{
public:
    SceneName GetName() const override { return SceneName::Title; }
    std::optional<DirectX::SimpleMath::Color> GetBackgroundColor() const override { return StageEnvironment::GetBackgroundColor(GetDefinition()); }
    const Texture* GetSkyboxTexture() const override { return m_Environment.GetSkyboxTexture(GetDefinition()); }
    std::optional<DistanceFogSettings> GetDistanceFog() const override { return m_Environment.GetDistanceFog(GetDefinition(), GetLighting()); }
    std::optional<DustVeilSettings> GetDustVeil() const override { return m_Environment.GetDustVeil(GetDefinition(), GetLighting()); }
    bool HasFootprintTerrain() const override { return StageEnvironment::HasFootprintTerrain(GetDefinition()); }
    bool IsFootprintDrawingEnabled() const override { return StageEnvironment::IsFootprintDrawingEnabled(GetDefinition()); }
    bool IsPreloadRequired() const override { return true; }
    bool PreloadResources(const std::atomic_bool& cancelled, std::string& error) override;
    bool Initialize(Game& game, std::string& error) override;
    /// 操作は受け付けないが、演出中と同じく世界は動かす。
    bool IsGameplayActive() const override { return false; }
    bool IsWorldRunning() const override { return true; }
    void Update(Game& game, float deltaTime) override;
    void UpdateUI(float realDeltaTime) override { m_UIManager.Update(realDeltaTime); }
    void UpdatePresentation(Game& game, float realDeltaTime) override;
    void DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input) override;

private:
    const SceneDefinition& GetDefinition() const;

    SceneDefinition m_Definition;
    CutsceneDefinition m_Shots;
    // Game が持つ配置の対応表を借りる。
    const SceneDefinitionApplier* m_DefinitionApplier = nullptr;
    StageEnvironment m_Environment;
    TitleShowcaseUIManager m_UIManager;
    // 再生中の演出を破棄時に終わらせるため、最後に宣言する。
    CutsceneSystem m_Cutscenes;
};
