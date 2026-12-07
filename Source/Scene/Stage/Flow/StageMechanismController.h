#pragma once

#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "Scene/Stage/Flow/StageCutscene.h"

class CutsceneSystem;
class SceneDefinitionApplier;
class StageProgress;

/// 撃破条件を満たした機関から、扉を開く操作または演出の開始を要求する。
class StageMechanismController final
{
public:
    StageMechanismController() = default;
    StageMechanismController(const StageMechanismController&) = delete;
    StageMechanismController& operator=(const StageMechanismController&) = delete;

    void Initialize(const SceneDefinition& definition, const SceneDefinitionApplier& objects);
    /// 再生中の演出がない時に呼ぶ。同じルールの達成状態と待機中の演出 ID を引き継ぐ。
    void Rebuild(const SceneDefinition& definition);
    /// 撃破進捗を検査する。成立済みのルールは繰り返さない。
    void UpdateRules(const StageProgress& progress);
    /// 待機中の演出を一件開始する。開始できなければ次の機会に持ち越す。
    void PlayPendingCutscene(CutsceneSystem& cutscenes);

private:
    std::shared_ptr<StageDoor> FindDoor(const std::string& id) const;

    struct RuleState
    {
        StageMechanismDefinition Definition;
        bool HasTriggered = false;
    };
    const SceneDefinitionApplier* m_Objects = nullptr;
    std::vector<RuleState> m_Rules;
    std::vector<StageCutscene> m_StageCutscenes;
    std::deque<std::string> m_PendingCutscenes;
};
