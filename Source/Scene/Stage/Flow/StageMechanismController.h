#pragma once

#include <atomic>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "Scene/Stage/Flow/StageCutscene.h"
#include "Scene/Stage/Flow/StageDoor.h"

class CutsceneSystem;
class SceneDefinitionApplier;
struct SceneDefinition;

// 現在のステージのロックと、開いた時に動く扉・演出を持つ。
class StageMechanismController final
{
public:
    StageMechanismController() = default;
    StageMechanismController(const StageMechanismController&) = delete;
    StageMechanismController& operator=(const StageMechanismController&) = delete;

    static bool PreloadResources(const SceneDefinition& definition, const std::atomic_bool& cancelled, std::string& error);
    bool Initialize(const SceneDefinition& definition, const SceneDefinitionApplier& objects, std::string& error);
    // 演出を再生していないときに呼ぶ。動いている扉は開き切ってから作り直す。
    bool Rebuild(const SceneDefinition& definition, std::string& error);
    void Clear();
    void UpdateLocks();
    void PlayPendingCutscene(CutsceneSystem& cutscenes);
    void UpdateDoors(float deltaTime);
    void FinishDoors();

private:
    void Unlock(const std::string& lockId);

    // Game が持つ配置の対応表を借りる。
    const SceneDefinitionApplier* m_Objects = nullptr;

    struct LockState
    {
        StageLockDefinition Definition;
        bool IsUnlocked = false;
    };
    std::vector<LockState> m_Locks;
    std::vector<StageDoor> m_Doors;
    std::vector<std::unique_ptr<StageCutscene>> m_StageCutscenes;
    std::deque<StageCutscene*> m_PendingCutscenes;
};
