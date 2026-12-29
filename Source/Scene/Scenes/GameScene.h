#pragma once

#include "Scene/SceneBase.h"
#include "Scene/Stage/StageController.h"
#include "Scene/Stage/StageEnvironment.h"
#include "Scene/Stage/StageMap.h"
#include "UI/HUD/GameUIManager.h"
#include <utility>
#include <vector>
#if defined(_DEBUG)
#include "Tools/Editor/ImGui_CombatHUD.h"
#endif

class PlayableCharacterBase;

/// ステージと UI を持ち、ステージの終了要求を Scene の切り替えへつなぐ。
class GameScene final : public SceneBase
{
public:
    GameScene() = default;
    /// Editor が検証した配置を受け取り、ファイルを変更せずに再構築する。
    GameScene(SceneDefinition definition, std::string sourcePath);
    SceneName GetName() const override { return SceneName::GAME; }
    DayNightSettings GetDayNight() const override { return GetDefinition().DayNight; }
    EnvironmentData GetEnvironment(float night) const override { return m_Environment.GetRenderData(night); }
    StageWeather GetWeather() const { return m_Environment.GetWeather(); }
    bool HasFootprintTerrain() const override { return StageEnvironment::HasFootprintTerrain(GetDefinition()); }
    bool IsFootprintDrawingEnabled() const override { return StageEnvironment::IsFootprintDrawingEnabled(GetDefinition()); }
    bool Initialize(Game& game, std::string& error) override;
    bool IsPreloadRequired() const override { return true; }
    bool PreloadResources(const std::atomic_bool& cancelled, std::string& error) override;
    void Update(Game& game, float gameDeltaTime, float realDeltaTime) override;
    void UpdateUI(float realDeltaTime) override;
    bool IsGameplayActive() const override { return !m_Stage.GetCutsceneSkip().IsFading() && m_Stage.IsGameplayActive(); }
    bool IsWorldRunning() const override
    {
#if defined(_DEBUG)
        // 待機中に撃破対象の死亡アニメーションが終わり、消えてしまうのを防ぐ。
        if (IsWaitingForEditorCamera()) return false;
#endif
        return IsGameplayActive() || m_Stage.IsCutscenePlaying();
    }
    float GetWorldSpeed() const override { return m_Stage.GetWorldSpeed(); }
#if defined(_DEBUG)
    bool IsWaitingForEditorCamera() const override { return m_Stage.IsWaitingForEditorCamera(); }
    bool CanPreviewCutscene() const override { return IsGameplayActive() && !m_Preview; }
    std::string TakePreviewError() override
    {
        if (!m_PreviewError.empty()) return std::exchange(m_PreviewError, {});
        return m_Stage.TakePlaybackError();
    }
    bool PreviewCutscene(const CutsceneDefinition& definition) override;
    void OnCutsceneRenamed(const std::string& id, const std::string& newId) override { m_Stage.RenameCutscene(id, newId); }
#endif
    /// 演出を飛ばす暗転から明けるまではポーズさせない。ポーズ中は更新が止まり、黒が残るため。
    bool CanPause() const override { return !m_Stage.GetCutsceneSkip().IsFading(); }
    void UpdatePresentation(Game& game, float realDeltaTime) override;
    void DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input) override;
#if defined(_DEBUG)
    bool PrepareWeatherChanges(const SceneDefinition& definition, std::string& error) override
    {
        return m_Environment.PrepareWeatherChanges(GetDefinition(), definition, error);
    }
    std::unique_ptr<SceneBase> CreateWithDefinition(const SceneDefinition& definition) const override
    {
        return std::make_unique<GameScene>(definition, GetSourcePath());
    }
#endif
    const StageAreaDefinition* GetCurrentArea() const { return m_Stage.GetCurrentArea(); }
    const SceneDefinition& GetDefinition() const { return m_Stage.GetDefinition(); }
    const std::string& GetSourcePath() const override { return m_Stage.GetSourcePath(); }

private:
    void ApplyAreaSettings();
    void UpdateWeatherParticles();
    /// 今いる区域の画像と、主役の位置と向き。小地図のない関卡では値を持たない。
    std::optional<MinimapUIState> MakeMinimapState(const PlayableCharacterBase& player, const Camera& camera) const;
#if defined(_DEBUG)
    /// F3 で配置や区域を変えたら、小地図を描き直す。
    void RebuildEditedMap(Game& game);
#endif

#if defined(_DEBUG)
    std::optional<CutsceneDefinition> m_Preview;
    std::string m_PreviewError;
#endif
    StageController m_Stage;
    StageEnvironment m_Environment;
    StageMap m_StageMap;
    GameUIManager m_UIManager;
#if defined(_DEBUG)
    ImGui_CombatHUD m_HUDEditor;
    // 小地図へ反映済みの、F3 の編集の番号。
    std::uint64_t m_MapObjectRevision = 0;
    std::uint64_t m_MapSettingsRevision = 0;
#endif
    // 当フレームの表示値。配列の領域だけを再利用し、UI へ渡す前に作り直す。
    std::vector<ActionHint> m_ActionHints;
    bool m_IsGameOverRetrySelected = true;
    // 演出中に押し続けていた確認入力は、いったん放すまで受け付けない。
    bool m_IsEndPromptInputArmed = false;
    bool m_IsPresentationStartingThisFrame = false;
};
