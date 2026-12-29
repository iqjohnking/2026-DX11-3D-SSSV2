#include "Scene/Stage/StageMechanismController.h"

#include <algorithm>
#include <utility>

#include <Windows.h>

#include "Cutscene/CutsceneSystem.h"

#include "Object/Character/EnemyBase.h"
#include "Object/Terrain/StageDoor.h"
#include "Object/Trigger/GoalObject.h"
#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/Stage/StageProgress.h"

void StageMechanismController::Initialize(const SceneDefinition& definition, const SceneDefinitionApplier& objects)
{
    m_Objects = &objects;
    m_Rules.clear();
    m_PendingCutscenes.clear();
    m_RequestedVictory.clear();
    Rebuild(definition);
}

void StageMechanismController::Rebuild(const SceneDefinition& definition)
{
    std::vector<RuleState> rules;
    for (const StageMechanismDefinition& rule : definition.Mechanisms)
    {
        const bool hasTriggered = std::any_of(m_Rules.begin(), m_Rules.end(),
            [&rule](const RuleState& old) { return old.HasTriggered && old.Definition == rule; });
        rules.push_back({rule, hasTriggered});
    }
    m_Rules = std::move(rules);
}

#if defined(_DEBUG)
void StageMechanismController::RenameCutscene(const std::string& id, const std::string& newId)
{
    for (RuleState& rule : m_Rules)
    {
        if (rule.Definition.IsCutsceneAction() && rule.Definition.TargetId == id)
        {
            rule.Definition.TargetId = newId;
        }
    }
    std::replace(m_PendingCutscenes.begin(), m_PendingCutscenes.end(), id, newId);
    if (m_RequestedVictory == id)
    {
        m_RequestedVictory = newId;
    }
}
#endif

void StageMechanismController::UpdateRules(const StageProgress& progress)
{
    for (RuleState& rule : m_Rules)
    {
        if (rule.HasTriggered) continue;

        const StageMechanismDefinition& definition = rule.Definition;
        if (!IsSatisfied(definition, progress)) continue;

        switch (definition.ActionType)
        {
        case StageMechanismDefinition::Action::OpenDoor:
            if (!OpenDoor(definition.TargetId)) continue;
            break;
        case StageMechanismDefinition::Action::PlayCutscene:
            m_PendingCutscenes.push_back(definition.TargetId);
            break;
        case StageMechanismDefinition::Action::SummonEnemies:
            SummonEnemies(definition.SummonIds);
            break;
        case StageMechanismDefinition::Action::Victory:
            RequestVictory(definition.TargetId);
            break;
        }
        rule.HasTriggered = true;
    }
    if (IsGoalTouched())
    {
        RequestVictory(kGoalVictoryCutscene);
    }
}

void StageMechanismController::PlayPendingCutscene(CutsceneSystem& cutscenes)
{
    // 始められない演出があっても、後ろで待っている演出は続けて試す。
    while (!m_PendingCutscenes.empty())
    {
        const std::string id = m_PendingCutscenes.front();
        m_PendingCutscenes.pop_front();
        const auto& clips = m_Objects->GetAppliedDefinition().PreparedCutscenes;
        const auto found = clips.find(id);
        if (found == clips.end())
        {
            OutputDebugStringA(("Missing stage cutscene: " + id + "\n").c_str());
            continue;
        }
        const auto& definition = found->second;
        if (cutscenes.Play(definition)) return;
        OutputDebugStringA(("Cutscene failed: " + id + "\n").c_str());
        cutscenes.ApplyRequiredEvents(definition);
    }
}

void StageMechanismController::UpdateDoors(float deltaTime)
{
    for (const SceneObjectDefinition& definition : m_Objects->GetAppliedDefinition().Objects)
    {
        if (definition.Type != SceneObjectType::StageDoor) continue;

        if (const std::shared_ptr<StageDoor> door = std::dynamic_pointer_cast<StageDoor>(m_Objects->FindObject(definition.Id)))
        {
            door->UpdateMovement(deltaTime);
        }
    }
}

bool StageMechanismController::OpenDoor(const std::string& id)
{
    const std::shared_ptr<StageDoor> door = FindDoor(id);
    if (!door) return false;

    door->Open();
    return true;
}

bool StageMechanismController::CloseDoor(const std::string& id)
{
    const std::shared_ptr<StageDoor> door = FindDoor(id);
    if (!door) return false;

    door->Close();
    return true;
}

void StageMechanismController::FinishDoor(const std::string& id)
{
    if (const std::shared_ptr<StageDoor> door = FindDoor(id)) door->FinishMovement();
}

bool StageMechanismController::CanSummonEnemies(const std::vector<std::string>& ids) const
{
    return std::all_of(ids.begin(), ids.end(), [this](const std::string& id) { return FindEnemy(id) != nullptr; });
}

void StageMechanismController::SummonEnemies(const std::vector<std::string>& ids)
{
    for (const std::string& id : ids)
    {
        const std::shared_ptr<EnemyBase> enemy = FindEnemy(id);
        if (enemy && !enemy->IsActive() && enemy->GetHealth() > 0) enemy->SetActive(true);
    }
}

bool StageMechanismController::IsSatisfied(const StageMechanismDefinition& rule, const StageProgress& progress) const
{
    switch (rule.ConditionType)
    {
    case StageMechanismDefinition::Condition::DefeatCount:
        return progress.GetDefeatedEnemyCount() >= static_cast<std::size_t>(rule.EnemyCount);
    case StageMechanismDefinition::Condition::DefeatEnemies:
        return std::all_of(rule.EnemyIds.begin(), rule.EnemyIds.end(),
            [&progress](const std::string& id) { return progress.HasDefeatedEnemy(id); });
    case StageMechanismDefinition::Condition::ReachCheckpoint:
    {
        const std::shared_ptr<GoalObject> checkpoint = std::dynamic_pointer_cast<GoalObject>(m_Objects->FindObject(rule.CheckpointId));
        return checkpoint && checkpoint->IsPlayerTouching();
    }
    }
    return false;
}

bool StageMechanismController::IsGoalTouched() const
{
    return std::ranges::any_of(m_Objects->GetAppliedDefinition().Objects, [this](const SceneObjectDefinition& definition)
    {
        if (definition.Type != SceneObjectType::Goal) return false;

        const std::shared_ptr<GoalObject> goal = std::dynamic_pointer_cast<GoalObject>(m_Objects->FindObject(definition.Id));
        return goal && goal->IsPlayerTouching();
    });
}

void StageMechanismController::RequestVictory(const std::string& request)
{
    if (m_RequestedVictory.empty())
    {
        m_RequestedVictory = request;
    }
}

std::shared_ptr<EnemyBase> StageMechanismController::FindEnemy(const std::string& id) const
{
    const std::shared_ptr<EnemyBase> enemy = std::dynamic_pointer_cast<EnemyBase>(m_Objects->FindObject(id));
    return (enemy && !enemy->IsDestroyRequested()) ? enemy : nullptr;
}

std::shared_ptr<StageDoor> StageMechanismController::FindDoor(const std::string& id) const
{
    const std::shared_ptr<StageDoor> door = std::dynamic_pointer_cast<StageDoor>(m_Objects->FindObject(id));
    return (door && door->IsActive()) ? door : nullptr;
}
