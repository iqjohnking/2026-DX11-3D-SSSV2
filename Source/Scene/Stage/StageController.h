#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include "Scene/Stage/Area/StageAreaController.h"
#include "Cutscene/CutsceneSystem.h"
#include "Scene/Stage/Flow/StageFlowController.h"
#include "Scene/Stage/StageProgress.h"
#include "Scene/Stage/Flow/StageMechanismController.h"

class Game;
class ObjectBase;
class PlayableCharacterBase;
class SceneDefinitionApplier;
class Texture;

/// 遊び中のステージ。オブジェクトの所有と毎フレームの世界更新は Game に残す。
class StageController final
{
public:
    StageController() = default;
    StageController(SceneDefinition definition, std::string sourcePath);
    // 再生中の演出を借用するため、ステージの複製と移動を禁止する。
    StageController(const StageController&) = delete;
    StageController& operator=(const StageController&) = delete;
    bool PreloadResources(const std::atomic_bool& cancelled, std::string& error);
    /// 選んだ区画の光源・霧と天気を一緒に場面へ渡す。
    struct AreaRequest
    {
        AreaLightingSettings Target;
        float BlendSeconds = 0.0f;
        StageWeather Weather = StageWeather::None;
    };
    bool Initialize(Game& game, std::string& error);
    /// 通常プレイの進行を更新する。deltaTime は通常プレイ中の扉に使う実時間。
    void Update(Game& game, float deltaTime);
    /// 場面へ渡す区画設定の要求を取り出し、保存していた要求を消す。要求がなければ nullopt。
    std::optional<AreaRequest> TakeAreaRequest() { return std::exchange(m_AreaRequest, std::nullopt); }
    void UpdatePresentation(float realDeltaTime);
    bool IsCutscenePlaying() const { return m_Cutscenes.IsPlaying(); }
    bool CanSkipCutscene() const { return m_Cutscenes.CanSkip(); }
    /// 暗転の進み具合を演出へ渡す。remaining は 1 から 0。
    void SetCutsceneSkipFade(float remaining) { m_Cutscenes.SetSkipFade(remaining); }
    /// 再生中の演出を最後まで進めた結果にし、完了としてステージの進行に渡す。
    void SkipCutscene();
    /// 演出の覆い（0〜1）。
    float GetCutsceneOverlayAlpha() const { return m_Cutscenes.GetOverlayAlpha(); }
#if defined(_DEBUG)
    /// 編集中の演出を試しに再生する。遊び中だけ始められる。
    bool PreviewCutscene(const CutsceneDefinition& definition) { return IsGameplayActive() && m_Cutscenes.Play(definition); }
#endif
    bool IsGameplayActive() const { return m_FlowController.IsGameplayActive() && !m_Cutscenes.IsPlaying(); }
    /// 演出中も世界は動かし続ける。敗北・勝利の確認待ちでは止める。
    bool IsWorldRunning() const { return IsGameplayActive() || m_Cutscenes.IsPlaying(); }
    const StageFlowController& GetFlowController() const { return m_FlowController; }
    std::shared_ptr<PlayableCharacterBase> GetPlayer() const;
    const StageAreaDefinition* GetCurrentArea() const;
    const SceneDefinition& GetDefinition() const;
    const std::string& GetSourcePath() const { return m_SourcePath; }

private:
    void UpdateGameplay(Game& game);
    // 適用できた Area の選択を返す。変化がなければ空。
    std::optional<StageAreaSelection> ApplyPlayerAreaSettings(Game& game);
    // 配置したキャラクターの被弾を、ヒットストップとカメラの揺れへつなぐ。キャラクター側はどちらも参照しない。
    void BindCharacterFeedback();
    void UpdateDoors(float deltaTime);
    // 粒子の地面追従へ、今の地形の高度場を渡す。地形オブジェクトが世界に入った後に呼ぶ。
    void UpdateParticleGroundQuery(Game& game);
    SceneDefinition m_Definition;
    std::string m_SourcePath = "assets/stage/sandglass_route.json";
    bool m_IsFileLoadPending = true;
    // Game が持つ配置の対応表を借りる。ステージ自身は世界オブジェクトを所有しない。
    SceneDefinitionApplier* m_DefinitionApplier = nullptr;
    std::weak_ptr<PlayableCharacterBase> m_Player;
    std::shared_ptr<const Texture> m_GroundIndicatorTexture;
    StageAreaController m_AreaController;
    std::optional<AreaRequest> m_AreaRequest;
    StageFlowController m_FlowController;
    std::shared_ptr<StageProgress> m_Progress;
    StageMechanismController m_Mechanisms;
    bool m_IsParticleGroundQueryReady = false;
#if defined(_DEBUG)
    std::uint64_t m_AppliedSettingsRevision = 0;
    std::uint64_t m_AppliedObjectRevision = 0;
#endif
    // 再生中の演出を破棄時に終わらせるため、演出の持ち主より後に宣言する。
    CutsceneSystem m_Cutscenes;
};
