#include "Tools/Editor/Scene/ImGui_StageLocks.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>

#include "Camera/CameraManager.h"
#include "Graphics/Particles/ParticleEffectPresets.h"
#include "Tools/Editor/Scene/SceneEditor.h"

using DirectX::SimpleMath::Vector3;

namespace
{
    using Kind = EditorSelection::Kind;

    // 検証は読み込みと同じ規則で SetDefinition が行う。通らなければ編集稿は変わらず、理由を表示する。
    bool Apply(SceneEditor& editor, const SceneDefinition& next)
    {
        std::string error;
        const bool isApplied = editor.SetDefinition(next, true, error);
        editor.SetMessage(error);
        return isApplied;
    }

    template<typename Exists>
    std::string MakeId(const char* prefix, Exists exists)
    {
        for (int index = 1;; ++index)
        {
            const std::string id = prefix + std::to_string(index);
            if (!exists(id)) return id;
        }
    }

    StageLockDefinition* FindLock(SceneDefinition& definition, const std::string& id)
    {
        const auto found = std::find_if(definition.Locks.begin(), definition.Locks.end(), [&id](const StageLockDefinition& lock) { return lock.Id == id; });
        return (found != definition.Locks.end()) ? &*found : nullptr;
    }

    StageCutsceneDefinition* FindCutscene(SceneDefinition& definition, const std::string& id)
    {
        const auto found = std::find_if(definition.Cutscenes.begin(), definition.Cutscenes.end(), [&id](const StageCutsceneDefinition& cutscene) { return cutscene.Id == id; });
        return (found != definition.Cutscenes.end()) ? &*found : nullptr;
    }

    StageDoorDefinition* FindDoor(SceneDefinition& definition, const std::string& id)
    {
        const auto found = std::find_if(definition.Doors.begin(), definition.Doors.end(), [&id](const StageDoorDefinition& door) { return door.Id == id; });
        return (found != definition.Doors.end()) ? &*found : nullptr;
    }

    std::string MakeLockId(SceneDefinition& definition)
    {
        return MakeId("lock_", [&definition](const std::string& id) { return FindLock(definition, id) != nullptr; });
    }

    // 演出の止め絵に使う、いま画面に映っている視点。
    bool GetCurrentView(Vector3& position, Vector3& target)
    {
        const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
        if (!cameras) return false;

        position = cameras->GetCamera().GetPosition();
        target = cameras->GetCamera().GetTarget();
        return true;
    }

    bool SelectLock(const char* label, const SceneDefinition& definition, std::string& lockId)
    {
        bool isChanged = false;
        if (ImGui::BeginCombo(label, lockId.c_str()))
        {
            for (const StageLockDefinition& lock : definition.Locks)
            {
                if (ImGui::Selectable(lock.Id.c_str(), lock.Id == lockId))
                {
                    lockId = lock.Id;
                    isChanged = true;
                }
            }
            ImGui::EndCombo();
        }
        return isChanged;
    }

    // ロックへ跳ぶ。数値を触る列の右に置く。
    void JumpButton(SceneEditor& editor, Kind kind, const std::string& id)
    {
        ImGui::SameLine();
        ImGui::PushID(id.c_str());
        if (ImGui::SmallButton("Go") && !id.empty())
        {
            editor.Select(kind, id);
        }
        ImGui::PopID();
    }

    // 入力中は反映せず、Enter で確定した名前を返す。
    bool EditId(const std::string& id, std::string& renamed)
    {
        std::array<char, 256> buffer{};
        std::snprintf(buffer.data(), buffer.size(), "%s", id.c_str());
        const bool isEntered = ImGui::InputText("Id", buffer.data(), buffer.size(), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SetItemTooltip("Press Enter to rename.");
        renamed = buffer.data();
        return isEntered && !renamed.empty() && renamed != id;
    }

    void DeleteButton(SceneEditor& editor, const SceneDefinition& next)
    {
        // 数値を調整中に誤って押さないよう、頁の最後に置く。
        ImGui::SeparatorText("Manage");
        if (ImGui::Button("Delete") && Apply(editor, next))
        {
            editor.Select(Kind::Stage);
        }
        ImGui::SetItemTooltip("Refused while a cutscene or door still names it.");
    }

    // 手順の種類を変えた時、新しい種類で必要な値を埋める。
    void ResetStep(StageCutsceneStep& step, const SceneDefinition& definition)
    {
        if (step.Seconds <= 0.0f) step.Seconds = 1.0f;
        if (step.Type == StageCutsceneStep::Kind::Camera && step.CameraPosition == step.CameraTarget)
        {
            GetCurrentView(step.CameraPosition, step.CameraTarget);
        }
        if (step.Type == StageCutsceneStep::Kind::Unlock && step.LockId.empty() && !definition.Locks.empty())
        {
            step.LockId = definition.Locks.front().Id;
        }
    }

    bool DrawStep(SceneEditor& editor, const SceneDefinition& definition, StageCutsceneStep& step)
    {
        bool isChanged = false;
        int type = static_cast<int>(step.Type);
        if (ImGui::Combo("Type", &type, "Camera\0Unlock\0Wait\0Camera back\0"))
        {
            step.Type = static_cast<StageCutsceneStep::Kind>(type);
            ResetStep(step, definition);
            isChanged = true;
        }
        switch (step.Type)
        {
        case StageCutsceneStep::Kind::Camera:
            isChanged |= ImGui::DragFloat3("Position", &step.CameraPosition.x, 0.05f);
            isChanged |= ImGui::DragFloat3("Target", &step.CameraTarget.x, 0.05f);
            isChanged |= ImGui::DragFloat("Blend seconds", &step.Seconds, 0.01f, 0.01f, 30.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            if (ImGui::Button("Use current view"))
            {
                isChanged |= GetCurrentView(step.CameraPosition, step.CameraTarget);
            }
            ImGui::SetItemTooltip("Copies the view shown now. Fly there with the F1 editor camera first.");
            break;
        case StageCutsceneStep::Kind::Unlock:
            isChanged |= SelectLock("Lock", definition, step.LockId);
            JumpButton(editor, Kind::Lock, step.LockId);
            break;
        case StageCutsceneStep::Kind::Wait:
            isChanged |= ImGui::DragFloat("Seconds", &step.Seconds, 0.01f, 0.01f, 30.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            break;
        case StageCutsceneStep::Kind::CameraBack:
            isChanged |= ImGui::DragFloat("Blend seconds", &step.Seconds, 0.01f, 0.01f, 30.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::TextDisabled("Returns to the gameplay view from before the cutscene.");
            break;
        }
        return isChanged;
    }
}

void ImGui_StageLocks::AddLock(SceneEditor& editor)
{
    // 手動のロックは開く手順がないと検証に通らないため、敵を倒す条件で作る。
    SceneDefinition next = editor.GetDefinition();
    const auto enemy = std::find_if(next.Objects.begin(), next.Objects.end(), [](const SceneObjectDefinition& object)
        { return object.IsActive && (object.Type == SceneObjectType::EnemyRobot || object.Type == SceneObjectType::EnemyRobotRanged); });
    if (enemy == next.Objects.end())
    {
        editor.SetMessage("Place an enemy first, or add a lock from a cutscene with Add unlock (new lock).");
        return;
    }
    StageLockDefinition lock;
    lock.Id = MakeLockId(next);
    lock.Type = StageLockDefinition::Condition::DefeatEnemies;
    lock.EnemyIds.push_back(enemy->Id);
    next.Locks.push_back(lock);
    if (Apply(editor, next)) editor.Select(Kind::Lock, lock.Id);
}

void ImGui_StageLocks::AddCutscene(SceneEditor& editor)
{
    SceneDefinition next = editor.GetDefinition();
    if (next.Locks.empty())
    {
        editor.SetMessage("Add a lock first; a cutscene starts when its lock opens.");
        return;
    }
    StageCutsceneDefinition cutscene;
    cutscene.Id = MakeId("cutscene_", [&next](const std::string& id) { return FindCutscene(next, id) != nullptr; });
    cutscene.LockId = next.Locks.front().Id;
    cutscene.IsSkippable = true;
    StageCutsceneStep look{.Type = StageCutsceneStep::Kind::Camera, .Seconds = 0.75f};
    GetCurrentView(look.CameraPosition, look.CameraTarget);
    cutscene.Steps = {look, {.Type = StageCutsceneStep::Kind::Wait, .Seconds = 1.0f}, {.Type = StageCutsceneStep::Kind::CameraBack, .Seconds = 0.75f}};
    next.Cutscenes.push_back(cutscene);
    if (Apply(editor, next)) editor.Select(Kind::Cutscene, cutscene.Id);
}

void ImGui_StageLocks::DrawLock(SceneEditor& editor)
{
    const std::string id = editor.GetSelection().Id;
    SceneDefinition next = editor.GetDefinition();
    StageLockDefinition* lock = FindLock(next, id);
    if (!lock)
    {
        ImGui::TextDisabled("Lock was removed.");
        return;
    }
    if (std::string renamed; EditId(id, renamed))
    {
        // 名前で聞いている演出・手順・扉も付け替える。
        lock->Id = renamed;
        for (StageCutsceneDefinition& cutscene : next.Cutscenes)
        {
            if (cutscene.LockId == id) cutscene.LockId = renamed;
            for (StageCutsceneStep& step : cutscene.Steps)
            {
                if (step.LockId == id) step.LockId = renamed;
            }
        }
        for (StageDoorDefinition& door : next.Doors)
        {
            if (door.LockId == id) door.LockId = renamed;
        }
        if (Apply(editor, next)) editor.Select(Kind::Lock, renamed);
        return;
    }
    bool isChanged = false;
    int type = (lock->Type == StageLockDefinition::Condition::Manual) ? 1 : 0;
    if (ImGui::Combo("Opens when", &type, "Enemies are defeated\0A cutscene unlocks it\0"))
    {
        lock->Type = (type == 1) ? StageLockDefinition::Condition::Manual : StageLockDefinition::Condition::DefeatEnemies;
        // 敵の条件は一体以上いないと検証に通らないため、最初の敵を入れておく。
        const auto enemy = std::find_if(next.Objects.begin(), next.Objects.end(), [](const SceneObjectDefinition& object)
            { return object.IsActive && (object.Type == SceneObjectType::EnemyRobot || object.Type == SceneObjectType::EnemyRobotRanged); });
        if (type == 0 && lock->EnemyIds.empty() && enemy != next.Objects.end()) lock->EnemyIds.push_back(enemy->Id);
        isChanged = true;
    }
    if (lock->Type == StageLockDefinition::Condition::DefeatEnemies)
    {
        ImGui::SeparatorText("Enemies");
        for (const SceneObjectDefinition& object : next.Objects)
        {
            if (!object.IsActive || (object.Type != SceneObjectType::EnemyRobot && object.Type != SceneObjectType::EnemyRobotRanged)) continue;

            const auto found = std::find(lock->EnemyIds.begin(), lock->EnemyIds.end(), object.Id);
            bool isListed = found != lock->EnemyIds.end();
            if (ImGui::Checkbox(object.Id.c_str(), &isListed))
            {
                if (isListed) lock->EnemyIds.push_back(object.Id);
                else lock->EnemyIds.erase(found);
                isChanged = true;
            }
            JumpButton(editor, Kind::Object, object.Id);
        }
    }
    if (isChanged)
    {
        Apply(editor, next);
        return;
    }
    ImGui::SeparatorText("Used by");
    const SceneDefinition& definition = editor.GetDefinition();
    bool isUsed = false;
    for (const StageCutsceneDefinition& cutscene : definition.Cutscenes)
    {
        const bool isOpenedHere = std::any_of(cutscene.Steps.begin(), cutscene.Steps.end(),
            [&id](const StageCutsceneStep& step) { return step.Type == StageCutsceneStep::Kind::Unlock && step.LockId == id; });
        if (isOpenedHere && ImGui::Selectable(("Opened by cutscene " + cutscene.Id + "##opened").c_str())) editor.Select(Kind::Cutscene, cutscene.Id);
        if (cutscene.LockId == id && ImGui::Selectable(("Plays cutscene " + cutscene.Id + "##plays").c_str())) editor.Select(Kind::Cutscene, cutscene.Id);
        isUsed |= isOpenedHere || cutscene.LockId == id;
    }
    for (const StageDoorDefinition& door : definition.Doors)
    {
        if (door.LockId != id) continue;

        if (ImGui::Selectable(("Opens door " + door.Id).c_str())) editor.Select(Kind::Door, door.Id);
        isUsed = true;
    }
    if (!isUsed) ImGui::TextDisabled("Nothing listens to this lock yet.");

    SceneDefinition removed = definition;
    std::erase_if(removed.Locks, [&id](const StageLockDefinition& item) { return item.Id == id; });
    DeleteButton(editor, removed);
}

void ImGui_StageLocks::DrawCutscene(SceneEditor& editor)
{
    const std::string id = editor.GetSelection().Id;
    SceneDefinition next = editor.GetDefinition();
    StageCutsceneDefinition* cutscene = FindCutscene(next, id);
    if (!cutscene)
    {
        ImGui::TextDisabled("Cutscene was removed.");
        return;
    }
    if (std::string renamed; EditId(id, renamed))
    {
        cutscene->Id = renamed;
        if (Apply(editor, next)) editor.Select(Kind::Cutscene, renamed);
        return;
    }
    bool isChanged = SelectLock("Starts when", next, cutscene->LockId);
    ImGui::SetItemTooltip("Plays when this lock opens.");
    JumpButton(editor, Kind::Lock, cutscene->LockId);
    isChanged |= ImGui::Checkbox("Skippable", &cutscene->IsSkippable);

    ImGui::SeparatorText("Steps");
    std::vector<StageCutsceneStep>& steps = cutscene->Steps;
    for (std::size_t index = 0; index < steps.size(); ++index)
    {
        ImGui::PushID(static_cast<int>(index));
        ImGui::Text("%zu.", index + 1);
        ImGui::SameLine();
        if (ImGui::ArrowButton("Up", ImGuiDir_Up) && index > 0)
        {
            std::swap(steps[index], steps[index - 1]);
            isChanged = true;
        }
        ImGui::SameLine();
        if (ImGui::ArrowButton("Down", ImGuiDir_Down) && index + 1 < steps.size())
        {
            std::swap(steps[index], steps[index + 1]);
            isChanged = true;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove"))
        {
            steps.erase(steps.begin() + static_cast<std::ptrdiff_t>(index));
            ImGui::PopID();
            isChanged = true;
            break;
        }
        isChanged |= DrawStep(editor, next, steps[index]);
        ImGui::Separator();
        ImGui::PopID();
    }
    if (ImGui::Button("Add camera"))
    {
        StageCutsceneStep step{.Type = StageCutsceneStep::Kind::Camera, .Seconds = 0.75f};
        GetCurrentView(step.CameraPosition, step.CameraTarget);
        steps.push_back(step);
        isChanged = true;
    }
    ImGui::SetItemTooltip("Adds a camera move to the view shown now.");
    ImGui::SameLine();
    if (ImGui::Button("Add wait"))
    {
        steps.push_back({.Type = StageCutsceneStep::Kind::Wait, .Seconds = 1.0f});
        isChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Add camera back"))
    {
        steps.push_back({.Type = StageCutsceneStep::Kind::CameraBack, .Seconds = 0.75f});
        isChanged = true;
    }
    if (ImGui::Button("Add unlock (new lock)"))
    {
        // 手動のロックと、それを開く手順を一緒に作る。別々だと検証に通らない。
        StageLockDefinition lock{.Id = MakeLockId(next), .Type = StageLockDefinition::Condition::Manual};
        steps.push_back({.Type = StageCutsceneStep::Kind::Unlock, .LockId = lock.Id});
        next.Locks.push_back(lock);
        isChanged = true;
    }
    ImGui::SetItemTooltip("Creates a lock this cutscene opens. Point a door or another cutscene at it.");
    ImGui::SameLine();
    if (ImGui::Button("Add unlock") && !next.Locks.empty())
    {
        steps.push_back({.Type = StageCutsceneStep::Kind::Unlock, .LockId = next.Locks.front().Id});
        isChanged = true;
    }
    if (isChanged)
    {
        Apply(editor, next);
        return;
    }
    SceneDefinition removed = editor.GetDefinition();
    std::erase_if(removed.Cutscenes, [&id](const StageCutsceneDefinition& item) { return item.Id == id; });
    DeleteButton(editor, removed);
}

void ImGui_StageLocks::DrawDoor(SceneEditor& editor)
{
    const std::string id = editor.GetSelection().Id;
    SceneDefinition next = editor.GetDefinition();
    StageDoorDefinition* door = FindDoor(next, id);
    if (!door)
    {
        ImGui::TextDisabled("Door was removed.");
        return;
    }
    if (std::string renamed; EditId(id, renamed))
    {
        door->Id = renamed;
        if (Apply(editor, next)) editor.Select(Kind::Door, renamed);
        return;
    }
    ImGui::Text("Platform %s", door->ObjectId.c_str());
    JumpButton(editor, Kind::Object, door->ObjectId);
    bool isChanged = SelectLock("Opens when", next, door->LockId);
    ImGui::SetItemTooltip("Sinks when this lock opens.");
    JumpButton(editor, Kind::Lock, door->LockId);
    isChanged |= ImGui::DragFloat("Open seconds", &door->OpenSeconds, 0.01f, 0.01f, 30.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    isChanged |= ImGui::DragFloat("Drop distance", &door->DropDistance, 0.05f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::TreeNode("Advanced"))
    {
        isChanged |= ImGui::DragFloat("Shake distance", &door->ShakeDistance, 0.005f, 0.0f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Shake frequency", &door->ShakeFrequency, 0.1f, 0.0f, 60.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        std::array<char, 256> effect{};
        std::snprintf(effect.data(), effect.size(), "%s", door->SmokeEffect.c_str());
        if (ImGui::InputText("Smoke effect", effect.data(), effect.size(), ImGuiInputTextFlags_EnterReturnsTrue))
        {
            // 扉はステージを作り直す時に読むため、ここで繰り返す効果かを確かめておく。
            ParticleEffectData data;
            std::string error;
            if (!ParticleEffectPresets::Load(effect.data(), data, error)) editor.SetMessage(error);
            else if (!data.IsLooping) editor.SetMessage("Smoke effect must be a looping effect.");
            else
            {
                door->SmokeEffect = effect.data();
                isChanged = true;
            }
        }
        ImGui::SetItemTooltip("Looping particle effect name. Press Enter to apply.");
        for (std::size_t index = 0; index < door->SmokePositions.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            isChanged |= ImGui::DragFloat3("Smoke position", &door->SmokePositions[index].x, 0.05f);
            ImGui::SameLine();
            if (ImGui::SmallButton("Remove"))
            {
                door->SmokePositions.erase(door->SmokePositions.begin() + static_cast<std::ptrdiff_t>(index));
                ImGui::PopID();
                isChanged = true;
                break;
            }
            ImGui::PopID();
        }
        if (ImGui::Button("Add smoke position"))
        {
            const SceneObjectDefinition* platform = next.FindObject(door->ObjectId);
            door->SmokePositions.push_back(platform ? platform->InitialTransform.GetPosition() : Vector3::Zero);
            isChanged = true;
        }
        ImGui::TreePop();
    }
    if (isChanged)
    {
        Apply(editor, next);
        return;
    }
    SceneDefinition removed = editor.GetDefinition();
    std::erase_if(removed.Doors, [&id](const StageDoorDefinition& item) { return item.Id == id; });
    DeleteButton(editor, removed);
}

void ImGui_StageLocks::DrawPlatformDoor(SceneEditor& editor, const std::string& objectId)
{
    const SceneDefinition& definition = editor.GetDefinition();
    ImGui::SeparatorText("Door");
    const auto door = std::find_if(definition.Doors.begin(), definition.Doors.end(), [&objectId](const StageDoorDefinition& item) { return item.ObjectId == objectId; });
    if (door != definition.Doors.end())
    {
        ImGui::Text("Door %s (opens with %s)", door->Id.c_str(), door->LockId.c_str());
        JumpButton(editor, Kind::Door, door->Id);
        return;
    }
    if (!ImGui::Button("Make this a door")) return;

    if (definition.Locks.empty())
    {
        editor.SetMessage("Add a lock first; a door sinks when its lock opens.");
        return;
    }
    SceneDefinition next = definition;
    const SceneObjectDefinition* platform = next.FindObject(objectId);
    if (!platform) return;

    // 煙は既存の扉と同じ効果を使い、床の中心から出す。沈む距離は床の高さ分。
    StageDoorDefinition created{
        .Id = MakeId("door_", [&next](const std::string& id) { return FindDoor(next, id) != nullptr; }),
        .ObjectId = objectId,
        .LockId = next.Locks.front().Id,
        .OpenSeconds = 2.0f,
        .DropDistance = platform->Size.y * platform->InitialTransform.GetScale().y,
        .ShakeDistance = 0.085f,
        .ShakeFrequency = 9.0f,
        .SmokeEffect = "TrainingGateSmoke",
        .SmokePositions = {platform->InitialTransform.GetPosition()},
    };
    next.Doors.push_back(created);
    if (Apply(editor, next)) editor.Select(Kind::Door, created.Id);
}
