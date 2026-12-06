#pragma once

#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "Scene/Stage/Flow/StageCutscene.h"

class CutsceneSystem;
class SceneDefinitionApplier;
class StageProgress;

class StageMechanismController final
{
public:
    StageMechanismController() = default;
    StageMechanismController(const StageMechanismController&) = delete;
    StageMechanismController& operator=(const StageMechanismController&) = delete;

    void Initialize(const SceneDefinition& definition, const SceneDefinitionApplier& objects);
    void Rebuild(const SceneDefinition& definition);
    void UpdateRules(const StageProgress& progress);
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
