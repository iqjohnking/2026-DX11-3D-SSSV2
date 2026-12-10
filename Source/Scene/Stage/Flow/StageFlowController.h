#pragma once

#include <memory>
#include <string>
#include "Cutscene/CutsceneDefinition.h"

class CutsceneSystem;
class PlayableCharacterBase;
class SceneDefinitionApplier;

/// ステージの敗北・勝利条件を判定し、勝利演出（assets/cutscene/victory.json）から確認待ちまでの進行を管理する。
class StageFlowController final
{
public:
    StageFlowController() = default;
    StageFlowController(const StageFlowController&) = delete;
    StageFlowController& operator=(const StageFlowController&) = delete;
    bool Initialize(std::weak_ptr<PlayableCharacterBase> player, std::string& error);
    /// 死亡は勝利より優先し、死亡演出が終わるまでは Goal を判定しない。
    /// 敗北へ進むかゴール接触で勝利演出を始めた場合は true。開始できなければ次の更新で条件を確認し直す。
    bool ProcessConditions(const SceneDefinitionApplier& objects, CutsceneSystem& cutscenes);
    /// 勝利演出が終わったら確認待ちへ進み、確認待ちの間は止まった世界の中で決めポーズだけ進める。
    void UpdatePresentation(float realDeltaTime, const CutsceneSystem& cutscenes);
    bool IsGameplayActive() const { return m_Progress == Progress::Playing; }
    bool IsVictoryActive() const { return m_Progress == Progress::Victory || m_Progress == Progress::WaitingForConfirm; }
    bool IsGameOverActive() const { return m_Progress == Progress::GameOver; }
    bool IsWaitingForConfirm() const { return m_Progress == Progress::WaitingForConfirm; }

private:
    enum class Progress { Playing, Victory, WaitingForConfirm, GameOver };
    Progress m_Progress = Progress::Playing;
    CutsceneDefinition m_Victory;
    std::weak_ptr<PlayableCharacterBase> m_Player;
};
