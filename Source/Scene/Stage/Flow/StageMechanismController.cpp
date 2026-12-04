#include "Scene/Stage/Flow/StageMechanismController.h"

#include <algorithm>
#include <utility>

#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/Stage/CutsceneSystem.h"

// ===== 準備 =====

bool StageMechanismController::PreloadResources(const SceneDefinition& definition, const std::atomic_bool& cancelled, std::string& error)
{
    for (const StageDoorDefinition& door : definition.Doors)
    {
        if (!StageDoor::PreloadResources(door, cancelled, error)) return false;
    }
    return true;
}

bool StageMechanismController::Initialize(const SceneDefinition& definition, const SceneDefinitionApplier& objects, std::string& error)
{
    if (!Rebuild(definition, error)) return false;

    m_Objects = &objects;
    return true;
}

// ===== 開始 =====

void StageMechanismController::PlayPendingCutscene(CutsceneSystem& cutscenes)
{
    // 開始に失敗したら、次のフレームで再試行する。
    if (!m_PendingCutscenes.empty() && cutscenes.Play(*m_PendingCutscenes.front()))
    {
        m_PendingCutscenes.pop_front();
    }
}

// ===== 毎フレーム =====

void StageMechanismController::UpdateLocks()
{
    const SceneDefinitionApplier* objects = m_Objects;
    if (!objects) return;

    for (const LockState& lock : m_Locks)
    {
        if (lock.IsUnlocked || lock.Definition.Type != StageLockDefinition::Condition::DefeatEnemies) continue;

        // 敵は撃破演出の後で世界から外れる。見つからなくなった時点を倒したとみなす。
        const std::vector<std::string>& enemyIds = lock.Definition.EnemyIds;
        const bool isDefeated = std::none_of(enemyIds.begin(), enemyIds.end(),
            [objects](const std::string& id) { return objects->FindObject(id) != nullptr; });
        if (isDefeated)
        {
            // Unlock は m_Locks の要素を書き換えるだけで、配列は変えない。
            Unlock(lock.Definition.Id);
        }
    }
}

void StageMechanismController::UpdateDoors(float deltaTime)
{
    for (StageDoor& door : m_Doors)
    {
        door.Update(deltaTime);
    }
}

// ===== 終了 =====

void StageMechanismController::Clear()
{
    m_PendingCutscenes.clear();
    m_StageCutscenes.clear();
    m_Doors.clear();
    m_Locks.clear();
    m_Objects = nullptr;
}

void StageMechanismController::FinishDoors()
{
    for (StageDoor& door : m_Doors)
    {
        door.Finish();
    }
}

// ===== 細部 =====

// 開いたロックは ID で引き継ぐ。扉の物件は開いた位置のまま残るので、開け直さない。
bool StageMechanismController::Rebuild(const SceneDefinition& definition, std::string& error)
{
    FinishDoors();


    std::vector<LockState> locks;
    for (const StageLockDefinition& lock : definition.Locks)
    {
        const bool isUnlocked = std::any_of(m_Locks.begin(), m_Locks.end(),
            [&lock](const LockState& old) { return old.IsUnlocked && old.Definition.Id == lock.Id; });
        locks.push_back({lock, isUnlocked});
    }
    std::vector<StageDoor> doors(definition.Doors.size());
    for (std::size_t index = 0; index < definition.Doors.size(); ++index)
    {
        if (!doors[index].Initialize(definition.Doors[index], error)) return false;
    }
    std::vector<std::unique_ptr<StageCutscene>> cutscenes;
    for (const StageCutsceneDefinition& cutscene : definition.Cutscenes)
    {
        cutscenes.push_back(std::make_unique<StageCutscene>(cutscene, [this](const std::string& lockId) { Unlock(lockId); }));
    }
    m_Locks = std::move(locks);
    m_Doors = std::move(doors);
    m_StageCutscenes = std::move(cutscenes);
    m_PendingCutscenes.clear();
    return true;
}

void StageMechanismController::Unlock(const std::string& lockId)
{
    const SceneDefinitionApplier* objects = m_Objects;
    if (!objects) return;

    const auto found = std::find_if(m_Locks.begin(), m_Locks.end(),
        [&lockId](const LockState& lock) { return lock.Definition.Id == lockId; });
    if (found == m_Locks.end() || found->IsUnlocked) return;

    found->IsUnlocked = true;
    for (StageDoor& door : m_Doors)
    {
        if (door.GetDefinition().LockId == lockId)
        {
            door.Open(objects->FindObject(door.GetDefinition().ObjectId));
        }
    }
    for (const std::unique_ptr<StageCutscene>& cutscene : m_StageCutscenes)
    {
        if (cutscene->GetDefinition().LockId == lockId)
        {
            m_PendingCutscenes.push_back(cutscene.get());
        }
    }
}
