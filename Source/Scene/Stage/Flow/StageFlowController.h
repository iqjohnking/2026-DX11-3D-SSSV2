#pragma once

#include <memory>
#include <string>
#include "Audio/AudioSource.h"
#include "Scene/Stage/CutsceneSystem.h"
#include "Scene/Stage/Flow/VictorySettings.h"

class PlayableCharacterBase;
class SceneDefinitionApplier;

/// ステージの敗北・勝利条件を判定し、勝利演出から確認待ちまでの進行を管理する。
class StageFlowController final
{
public:
    // 演出が this を参照で持つため、複製と移動を禁止する。
    StageFlowController() = default;
    StageFlowController(const StageFlowController&) = delete;
    StageFlowController& operator=(const StageFlowController&) = delete;
    bool Initialize(std::weak_ptr<PlayableCharacterBase> player, std::string& error);
    /// 死亡は勝利より優先し、死亡演出が終わるまでは Goal を判定しない。
    /// 敗北へ進むかゴール接触で勝利演出を要求した場合は true。開始できなければ次の更新で条件を確認し直す。
    bool ProcessConditions(const SceneDefinitionApplier& objects, CutsceneSystem& cutscenes);
    /// finishedCutscene はこのフレームで CutsceneSystem が完了させた演出。
    void UpdatePresentation(float realDeltaTime, const CutsceneBase* finishedCutscene);
    bool IsGameplayActive() const { return m_Progress == Progress::Playing; }
    bool IsVictoryActive() const { return m_Progress == Progress::Victory || m_Progress == Progress::WaitingForConfirm; }
    bool IsGameOverActive() const { return m_Progress == Progress::GameOver; }
    bool IsWaitingForConfirm() const { return m_Progress == Progress::WaitingForConfirm; }

private:
    class VictoryCutscene final : public CutsceneBase
    {
    public:
        explicit VictoryCutscene(StageFlowController& flow) : m_Flow(flow) {}
        bool Begin() override { return m_Flow.BeginVictoryPresentation(); }
        bool Update(float realDeltaTime) override { return m_Flow.UpdateVictoryPresentation(realDeltaTime); }
        // 勝利カメラと決めポーズは確認待ちの間も残し、Scene の切り替えで片付ける。
        void End() override {}
        bool CanSkip() const override { return m_Flow.m_VictorySettings.IsSkippable; }
        void Skip() override { m_Flow.SkipVictoryPresentation(); }
        // 勝利音は暗転と一緒に小さくする。
        void SetSkipFade(float remaining) override { m_Flow.m_VictorySound.SetFade(remaining); }

    private:
        StageFlowController& m_Flow;
    };

    enum class Progress { Playing, Victory, WaitingForConfirm, GameOver };
    Progress m_Progress = Progress::Playing;
    VictorySettings m_VictorySettings;
    AudioSource m_VictorySound;
    std::weak_ptr<PlayableCharacterBase> m_Player;
    VictoryCutscene m_VictoryCutscene{ *this };
    void BeginVictory(CutsceneSystem& cutscenes);
    bool BeginVictoryPresentation();
    bool UpdateVictoryPresentation(float realDeltaTime);
    void SkipVictoryPresentation();
};
