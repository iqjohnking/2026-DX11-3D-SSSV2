#include "Scene/Stage/Flow/StageMechanismController.h"

#include <algorithm>
#include <utility>

#include "Object/Terrain/StageDoor.h"
#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/Stage/StageProgress.h"

void StageMechanismController::Initialize(const SceneDefinition& definition, const SceneDefinitionApplier& objects)
{
    m_Objects = &objects;
    m_Rules.clear();
    m_PendingCutscenes.clear();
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

    // 再生中の演出がない時にだけ呼ぶ。待っている演出は ID で引き継ぐ。
    std::vector<StageCutscene> cutscenes;
    cutscenes.reserve(definition.Cutscenes.size());
    for (const StageCutsceneDefinition& cutscene : definition.Cutscenes)
    {
        cutscenes.emplace_back(cutscene, [this](const std::string& id) { return FindDoor(id); });
    }

    m_Rules = std::move(rules);
    m_StageCutscenes = std::move(cutscenes);
}

void StageMechanismController::UpdateRules(const StageProgress& progress)
{
    for (RuleState& rule : m_Rules)
    {
        if (rule.HasTriggered) continue;

        const StageMechanismDefinition& definition = rule.Definition;
        const bool isSatisfied = definition.ConditionType == StageMechanismDefinition::Condition::DefeatCount
            ? progress.GetDefeatedEnemyCount() >= static_cast<std::size_t>(definition.EnemyCount)
            : std::all_of(definition.EnemyIds.begin(), definition.EnemyIds.end(),
                [&progress](const std::string& id) { return progress.HasDefeatedEnemy(id); });
        if (!isSatisfied) continue;

        if (definition.ActionType == StageMechanismDefinition::Action::OpenDoor)
        {
            const std::shared_ptr<StageDoor> door = FindDoor(definition.TargetId);
            if (!door) continue;

            door->Open();
        }
        else
        {
            m_PendingCutscenes.push_back(definition.TargetId);
        }
        rule.HasTriggered = true;
    }
}

void StageMechanismController::PlayPendingCutscene(CutsceneSystem& cutscenes)
{
    while (!m_PendingCutscenes.empty())
    {
        const std::string& id = m_PendingCutscenes.front();
        const auto found = std::find_if(m_StageCutscenes.begin(), m_StageCutscenes.end(),
            [&id](const StageCutscene& cutscene) { return cutscene.GetDefinition().Id == id; });
        // 開始できなければ次のフレームで試す。編集中に削除された演出は飛ばす。
        if (found != m_StageCutscenes.end() && !cutscenes.Play(*found)) return;

        m_PendingCutscenes.pop_front();
        if (found != m_StageCutscenes.end()) return;
    }
}

std::shared_ptr<StageDoor> StageMechanismController::FindDoor(const std::string& id) const
{
    const std::shared_ptr<StageDoor> door = std::dynamic_pointer_cast<StageDoor>(m_Objects->FindObject(id));
    return (door && door->IsActive()) ? door : nullptr;
}
