#pragma once

#include <cstdint>
#include <memory>
#include <utility>
#include "Cutscene/CutsceneSystem.h"
#include "Scene/SceneBase.h"
#include "Scene/Definition/SceneDefinition.h"
#include "Scene/Stage/StageEnvironment.h"
#include "UI/Title/TitleShowcaseUIManager.h"

class SceneDefinitionApplier;

/// 遊びとは別の関卡ファイルを置き、鏡頭の切り替えを演出として繰り返し流すタイトル。
/// 空・霧・天気は関卡と同じ StageEnvironment で描く。勝敗や区画の切り替えはない。
class DesertTitleScene final : public SceneBase
{
public:
    DesertTitleScene() = default;
    /// Editor が検証した配置で、ファイルを読み直さずに作り直す。
    explicit DesertTitleScene(SceneDefinition definition) : m_Definition(std::move(definition)), m_IsFileLoadPending(false) {}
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
    /// 導入の文字が終わってから歩行とカメラを同時に進める。
    bool IsGameplayActive() const override { return false; }
    bool IsWorldRunning() const override { return !m_UIManager.IsIntroPlaying(); }
    void Update(Game& game, float deltaTime) override;
    void UpdateUI(float realDeltaTime) override { m_UIManager.Update(realDeltaTime); }
    void UpdatePresentation(Game& game, float realDeltaTime) override;
    void DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input) override;
    const std::string& GetSourcePath() const override { return m_SourcePath; }
#if defined(_DEBUG)
    bool PrepareWeatherChanges(const SceneDefinition& definition, std::string& error) override
    {
        return m_Environment.PrepareWeatherChanges(GetDefinition(), definition, error);
    }
    std::unique_ptr<SceneBase> CreateWithDefinition(const SceneDefinition& definition) const override
    {
        return std::make_unique<DesertTitleScene>(definition);
    }
    void OnEditorModeChanged(bool isEnabled) override;
    bool PreviewCutscene(const CutsceneDefinition& definition) override;
    void OnCutsceneSaved(const CutsceneDefinition& definition) override;
#endif

private:
    bool PlayTitle(const CutsceneDefinition& shots);
    const SceneDefinition& GetDefinition() const;

    std::string m_SourcePath = "assets/stage/title_desert_20261210.json";
    SceneDefinition m_Definition;
    bool m_IsFileLoadPending = true;
#if defined(_DEBUG)
    // 編集で関卡設定が変わったら、光源と天気を新しい値へすぐ合わせる。
    std::uint64_t m_AppliedSettingsRevision = 0;
#endif
    CutsceneDefinition m_Shots;
    // Game が持つ配置の対応表を借りる。
    const SceneDefinitionApplier* m_DefinitionApplier = nullptr;
    StageEnvironment m_Environment;
    TitleShowcaseUIManager m_UIManager;
    // 再生中の演出を破棄時に終わらせるため、最後に宣言する。
    CutsceneSystem m_Cutscenes;
};
