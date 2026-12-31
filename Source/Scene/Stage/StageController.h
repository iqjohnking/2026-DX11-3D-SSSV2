#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include "Scene/Stage/Area/StageAreaController.h"
#include "Cutscene/CutsceneSkipController.h"
#include "Cutscene/CutsceneSystem.h"
#include "Scene/Stage/StageProgress.h"
#include "Scene/Stage/StageMechanismController.h"

class Game;
class ObjectBase;
class PlayableCharacterBase;
class SceneDefinitionApplier;
class Texture;

/// 遊び中のステージ。勝敗を判定し、区域・機関・演出を毎フレームの順に進める。
/// オブジェクトの所有と毎フレームの世界更新は Game に残す。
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
        AreaEnvironmentSettings Environment;
        float EnvironmentBlendSeconds = 0.0f;
        StageWeather Weather = StageWeather::None;
    };
    bool Initialize(Game& game, std::string& error);
    /// 通常プレイ中の扉はゲーム時間、訓練の再出現は実時間で進める。
    void Update(Game& game, float gameDeltaTime, float realDeltaTime);
    /// 場面へ渡す区画設定の要求を取り出し、保存していた要求を消す。要求がなければ nullopt。
    std::optional<AreaRequest> TakeAreaRequest() { return std::exchange(m_AreaRequest, std::nullopt); }
    void UpdatePresentation(float realDeltaTime);
    bool IsCutscenePlaying() const { return m_Cutscenes.IsPlaying(); }
    bool CanSkipCutscene() const { return m_Cutscenes.CanSkip(); }
    /// 演出を飛ばす長押しと暗転を実時間で進める。飛ばした演出は、完了としてステージの進行に渡す。
    void UpdateCutsceneSkip(const CutsceneSkipSettings& settings, float realDeltaTime);
    /// 演出を飛ばす長押しと暗転の進み具合。
    const CutsceneSkipController& GetCutsceneSkip() const { return m_CutsceneSkip; }
    /// 演出の覆い（0〜1）。
    float GetCutsceneOverlayAlpha() const { return m_Cutscenes.GetOverlayAlpha(); }
    /// 演出が出している字卡の名前と、出してからの秒数。名前が空なら無し。
    std::string_view GetCutsceneBannerName() const { return m_Cutscenes.GetBannerName(); }
    float GetCutsceneBannerElapsed() const { return m_Cutscenes.GetBannerElapsed(); }
#if defined(_DEBUG)
    bool IsWaitingForEditorCamera() const;
    void OmitIntro() { m_IsIntroOmitted = true; }
    std::string TakePlaybackError() { return m_Cutscenes.TakePlaybackError(); }
    bool PreviewCutscene(const CutsceneDefinition& definition);
    void RenameCutscene(const std::string& id, const std::string& newId) { m_Mechanisms.RenameCutscene(id, newId); }
#endif
    bool IsGameplayActive() const { return m_Outcome == Outcome::Playing && !m_Cutscenes.IsPlaying(); }
    /// 演出中も世界は動かし続ける。敗北・勝利の確認待ちでは止める。
    bool IsWorldRunning() const { return IsGameplayActive() || m_Cutscenes.IsPlaying(); }
    /// 演出が変えている世界の速さ。演出がなければ 1。
    float GetWorldSpeed() const { return m_Cutscenes.GetWorldSpeed(); }
    bool IsVictoryActive() const { return m_Outcome == Outcome::Victory || m_Outcome == Outcome::WaitingForConfirm; }
    /// 勝利の文字を出すか。勝利演出が出し始めるか、演出が終わるまでは false。
    bool IsVictoryTextVisible() const
    {
        return m_Outcome == Outcome::WaitingForConfirm || (m_Outcome == Outcome::Victory && m_Cutscenes.IsVictoryShown());
    }
    bool IsWaitingForConfirm() const { return m_Outcome == Outcome::WaitingForConfirm; }
    bool IsGameOverActive() const { return m_Outcome == Outcome::GameOver; }
    std::shared_ptr<PlayableCharacterBase> GetPlayer() const;
    const StageAreaDefinition* GetCurrentArea() const;
    const SceneDefinition& GetDefinition() const;
    const std::string& GetSourcePath() const { return m_SourcePath; }

private:
    // 遊んでいる → 勝利演出 → 確認待ち、または 遊んでいる → 敗北。
    enum class Outcome { Playing, Victory, WaitingForConfirm, GameOver };

    void UpdateGameplay(Game& game);

    // ===== 勝敗 =====
    // 世界の外へ落ちたキャラクターを、敵も主役も倒す。倒れた後は被弾で倒れた時と同じ流れで進む。
    void KillFallenCharacters(Game& game);
    // 死亡演出が終わって敗北へ進んだら true。
    bool CheckDefeat();
    // 待っている演出を始める。もう待ちがなく、勝ちが決まっていれば勝利演出を始める。死亡は勝利より優先する。
    void PlayNextCutscene();
    // 勝利演出が終わったら確認待ちへ進み、確認待ちの間は止まった世界の中で決めポーズだけ進める。
    void UpdateOutcome(float realDeltaTime);

    // ===== 区域 =====
    // 適用できた Area の選択を返す。変化がなければ空。
    std::optional<StageAreaSelection> ApplyPlayerAreaSettings(Game& game);
    void UpdatePlayerArea(Game& game, bool isLightingSnapRequested);
    // 敵は配置した位置の区域を一度だけ受け取る。演出や編集で後から足した敵もここで拾う。
    void AssignEnemyAreas(Game& game);

    // ===== 訓練場 =====
    // 倒されて消えた敵を、設定の秒数を待って配置した場所へ作り直す。
    void UpdateTraining(Game& game, float deltaTime);

    // 配置したキャラクターの被弾を、ヒットストップとカメラの揺れへつなぐ。キャラクター側はどちらも参照しない。
    void BindCharacterFeedback();
#if defined(_DEBUG)
    // F3 の編集を反映する。関卡設定が変わり、光源をすぐ合わせる必要があれば true。
    bool ApplyEditorChanges();
#endif
    SceneDefinition m_Definition;
    std::string m_SourcePath;
    bool m_IsFileLoadPending = true;
    // Game が持つ配置の対応表を借りる。ステージ自身は世界オブジェクトを所有しない。
    SceneDefinitionApplier* m_DefinitionApplier = nullptr;
    std::weak_ptr<PlayableCharacterBase> m_Player;
    std::shared_ptr<const Texture> m_GroundIndicatorTexture;
    StageAreaController m_AreaController;
    std::optional<AreaRequest> m_AreaRequest;
    Outcome m_Outcome = Outcome::Playing;
    std::shared_ptr<StageProgress> m_Progress;
    StageMechanismController m_Mechanisms;
    // 訓練場で、消えた敵の配置 ID と、消えてからの秒数。
    std::map<std::string, float> m_RespawnWaitSeconds;
#if defined(_DEBUG)
    bool m_IsIntroOmitted = false;
    std::uint64_t m_AppliedSettingsRevision = 0;
    std::uint64_t m_AppliedObjectRevision = 0;
#endif
    // 再生中の演出を破棄時に終わらせるため、演出の持ち主より後に宣言する。
    CutsceneSystem m_Cutscenes;
    CutsceneSkipController m_CutsceneSkip;
};
