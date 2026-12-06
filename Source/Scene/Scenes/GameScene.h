#pragma once

#include "Scene/SceneBase.h"
#include "Scene/Stage/StageController.h"
#include "Scene/Stage/StageWeatherSystem.h"
#include "UI/HUD/GameUIManager.h"
#include <vector>
#if defined(_DEBUG)
#include "Tools/Editor/ImGui_CombatHUD.h"
#endif

struct CutsceneSkipSettings;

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
    bool IsGameplayActive() const override { return m_SkipFade == SkipFade::None && m_Stage.IsGameplayActive(); }
    // 暗転から明けるまではポーズさせない。ポーズ中は更新が止まり、黒が残るため。
    bool CanPause() const override { return m_SkipFade == SkipFade::None; }
    void UpdatePresentation(Game& game, float realDeltaTime) override;
    void DrawUI(Game& game, Renderer& renderer, const Camera& camera, const InputActions& input) override;
#if defined(_DEBUG)
    // 編集稿を確定する前に、新しく選んだ天気の素材を確認する。
    bool PrepareWeatherChanges(const SceneDefinition& definition, std::string& error)
    {
        // 風素材を変えた編集稿は ApplyChanges が拒否するので、発射元にも取り込まない。
        if (definition.Wind != GetDefinition().Wind) return true;
        return m_Weather.PrepareEffects(definition, error);
    }
#endif
    const StageAreaDefinition* GetCurrentArea() const { return m_Stage.GetCurrentArea(); }
    const SceneDefinition& GetDefinition() const { return m_Stage.GetDefinition(); }
    const std::string& GetSourcePath() const { return m_Stage.GetSourcePath(); }

private:
    // 長押しで暗転し、画面が戻るまで遊びもリザルト操作も進めない。
    void UpdateCutsceneSkip(const CutsceneSkipSettings& settings, float deltaTime);
    void ResetCutsceneSkipInput();
    void ApplyAreaSettings();
    void UpdateWeatherParticles();

    enum class SkipFade { None, Out, Black, In };
    StageController m_Stage;
    StageWeatherSystem m_Weather;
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
    bool m_IsPresentationStartingThisFrame = false;
    SkipFade m_SkipFade = SkipFade::None;
    float m_SkipFadeAlpha = 0.0f;
    float m_SkipBlackSeconds = 0.0f;
    // 演出の前から押していた確認入力は、いったん放すまで長押しに数えない。
    bool m_IsSkipInputArmed = false;
    float m_SkipHoldSeconds = 0.0f;
    // 最後の入力からの秒数。提示はこの間だけ出し、その後で消える。
    float m_SkipPromptElapsed = 0.0f;
    bool m_IsSkipPromptShown = false;
    std::optional<float> m_SkipDeniedElapsed;
    // 遠景の砂塵が流れた量（ワールド単位の XZ）。ゲーム時間で進み、雑音の一周期ごとに巻き戻す。
    DirectX::SimpleMath::Vector2 m_DustOffset{};
    // 低空の紗幕の筋が風下へ流れた距離。雑音の一周期ごとに巻き戻す。
    float m_VeilTravel = 0.0f;
};
