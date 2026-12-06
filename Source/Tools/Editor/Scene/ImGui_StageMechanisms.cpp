#include "Tools/Editor/Scene/ImGui_StageMechanisms.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>

#include "Camera/CameraManager.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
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

    // ロック・演出・扉は、どれも Id で探す。
    template<typename T>
    T* FindById(std::vector<T>& items, const std::string& id)
    {
        const auto found = std::find_if(items.begin(), items.end(), [&id](const T& item) { return item.Id == id; });
        return (found != items.end()) ? &*found : nullptr;
    }

    bool IsActiveEnemy(const SceneObjectDefinition& object)
    {
        return object.IsActive && (object.Type == SceneObjectType::EnemyRobot || object.Type == SceneObjectType::EnemyRobotRanged);
    }

    bool IsActiveDoor(const SceneObjectDefinition& object)
    {
        return object.IsActive && object.Type == SceneObjectType::StageDoor;
    }

    std::string FirstDoor(const SceneDefinition& definition)
    {
        const auto found = std::find_if(definition.Objects.begin(), definition.Objects.end(), IsActiveDoor);
        return found == definition.Objects.end() ? std::string{} : found->Id;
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

    bool SelectTarget(const char* label, const SceneDefinition& definition, bool isDoor, std::string& id)
    {
        if (!ImGui::BeginCombo(label, id.c_str())) return false;

        bool isChanged = false;
        if (isDoor)
        {
            for (const SceneObjectDefinition& object : definition.Objects)
            {
                if (IsActiveDoor(object) && ImGui::Selectable(object.Id.c_str(), object.Id == id))
                {
                    id = object.Id;
                    isChanged = true;
                }
            }
        }
        else
        {
            for (const StageCutsceneDefinition& cutscene : definition.Cutscenes)
            {
                if (ImGui::Selectable(cutscene.Id.c_str(), cutscene.Id == id))
                {
                    id = cutscene.Id;
                    isChanged = true;
                }
            }
        }
        ImGui::EndCombo();
        return isChanged;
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
        ImGui::SetItemTooltip("Referenced targets must be removed from rules or cutscene steps first.");
    }

    bool DrawStep(const SceneDefinition& definition, StageCutsceneStep& step)
    {
        bool isChanged = false;
        switch (step.Type)
        {
        case StageCutsceneStep::Kind::Camera:
            ImGui::TextUnformatted("Camera");
            isChanged |= ImGui::DragFloat3("Position", &step.CameraPosition.x, 0.05f);
            isChanged |= ImGui::DragFloat3("Target", &step.CameraTarget.x, 0.05f);
            isChanged |= ImGui::DragFloat("Blend seconds", &step.Seconds, 0.01f, 0.01f, 30.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            if (ImGui::Button("Use current view"))
            {
                isChanged |= GetCurrentView(step.CameraPosition, step.CameraTarget);
            }
            ImGui::SetItemTooltip("Copies the view shown now. Fly there with the F1 editor camera first.");
            break;
        case StageCutsceneStep::Kind::OpenDoor:
            ImGui::TextUnformatted("Open door");
            isChanged |= SelectTarget("Door", definition, true, step.DoorId);
            break;
        case StageCutsceneStep::Kind::WaitForDoor:
            ImGui::TextUnformatted("Wait until door is open");
            isChanged |= SelectTarget("Door", definition, true, step.DoorId);
            break;
        case StageCutsceneStep::Kind::Wait:
            ImGui::TextUnformatted("Wait");
            isChanged |= ImGui::DragFloat("Seconds", &step.Seconds, 0.01f, 0.01f, 30.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            break;
        case StageCutsceneStep::Kind::CameraBack:
            ImGui::TextUnformatted("Camera back");
            isChanged |= ImGui::DragFloat("Blend seconds", &step.Seconds, 0.01f, 0.01f, 30.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::TextDisabled("Returns to the gameplay view from before the cutscene.");
            break;
        }
        return isChanged;
    }
}

// ===== 追加 =====

void ImGui_StageMechanisms::AddRule(SceneEditor& editor)
{
    SceneDefinition next = editor.GetDefinition();
    const std::string door = FirstDoor(next);
    if (door.empty() && next.Cutscenes.empty())
    {
        editor.SetMessage("Place a door or add a cutscene first.");
        return;
    }
    StageMechanismDefinition rule;
    rule.Id = MakeId("mechanism_", [&next](const std::string& id) { return FindById(next.Mechanisms, id) != nullptr; });
    rule.EnemyCount = 1;
    if (door.empty())
    {
        rule.ActionType = StageMechanismDefinition::Action::PlayCutscene;
        rule.TargetId = next.Cutscenes.front().Id;
    }
    else
    {
        rule.TargetId = door;
    }
    next.Mechanisms.push_back(rule);
    if (Apply(editor, next)) editor.Select(Kind::Mechanism, rule.Id);
}

void ImGui_StageMechanisms::AddCutscene(SceneEditor& editor)
{
    SceneDefinition next = editor.GetDefinition();
    StageCutsceneDefinition cutscene;
    cutscene.Id = MakeId("cutscene_", [&next](const std::string& id) { return FindById(next.Cutscenes, id) != nullptr; });
    cutscene.IsSkippable = true;
    cutscene.Steps.push_back({.Type = StageCutsceneStep::Kind::CameraBack, .Seconds = 0.75f});
    next.Cutscenes.push_back(cutscene);
    if (Apply(editor, next)) editor.Select(Kind::Cutscene, cutscene.Id);
}

void ImGui_StageMechanisms::DrawRule(SceneEditor& editor)
{
    const std::string id = editor.GetSelection().Id;
    SceneDefinition next = editor.GetDefinition();
    StageMechanismDefinition* rule = FindById(next.Mechanisms, id);
    if (!rule) return;

    if (std::string renamed; EditId(id, renamed))
    {
        rule->Id = renamed;
        if (Apply(editor, next)) editor.Select(Kind::Mechanism, renamed);
        return;
    }
    bool isChanged = false;
    int condition = static_cast<int>(rule->ConditionType);
    if (ImGui::Combo("Condition", &condition, "Defeat a number of enemies\0Defeat specific enemies\0"))
    {
        rule->ConditionType = static_cast<StageMechanismDefinition::Condition>(condition);
        if (rule->ConditionType == StageMechanismDefinition::Condition::DefeatEnemies)
        {
            const auto enemy = std::find_if(next.Objects.begin(), next.Objects.end(), IsActiveEnemy);
            if (enemy != next.Objects.end()) rule->EnemyIds = {enemy->Id};
        }
        else
        {
            rule->EnemyCount = 1;
        }
        isChanged = true;
    }
    if (rule->ConditionType == StageMechanismDefinition::Condition::DefeatCount)
    {
        int count = rule->EnemyCount;
        if (ImGui::InputInt("Enemies to defeat", &count, 1, 5, ImGuiInputTextFlags_EnterReturnsTrue) && count > 0 && count != rule->EnemyCount)
        {
            rule->EnemyCount = count;
            isChanged = true;
        }
    }
    else
    {
        for (const SceneObjectDefinition& object : next.Objects)
        {
            if (!IsActiveEnemy(object)) continue;

            const auto found = std::find(rule->EnemyIds.begin(), rule->EnemyIds.end(), object.Id);
            bool isSelected = found != rule->EnemyIds.end();
            if (ImGui::Checkbox(object.Id.c_str(), &isSelected))
            {
                if (isSelected)
                {
                    rule->EnemyIds.push_back(object.Id);
                    isChanged = true;
                }
                else if (rule->EnemyIds.size() > 1)
                {
                    rule->EnemyIds.erase(found);
                    isChanged = true;
                }
            }
        }
    }
    int action = static_cast<int>(rule->ActionType);
    if (ImGui::Combo("Action", &action, "Open door\0Play cutscene\0"))
    {
        rule->ActionType = static_cast<StageMechanismDefinition::Action>(action);
        rule->TargetId = rule->ActionType == StageMechanismDefinition::Action::OpenDoor ? FirstDoor(next) :
            (next.Cutscenes.empty() ? std::string{} : next.Cutscenes.front().Id);
        isChanged = true;
    }
    isChanged |= SelectTarget("Target", next, rule->ActionType == StageMechanismDefinition::Action::OpenDoor, rule->TargetId);
    if (isChanged)
    {
        Apply(editor, next);
        return;
    }
    std::erase_if(next.Mechanisms, [&id](const StageMechanismDefinition& item) { return item.Id == id; });
    DeleteButton(editor, next);
}

void ImGui_StageMechanisms::DrawCutscene(SceneEditor& editor)
{
    const std::string id = editor.GetSelection().Id;
    SceneDefinition next = editor.GetDefinition();
    StageCutsceneDefinition* cutscene = FindById(next.Cutscenes, id);
    if (!cutscene) return;

    if (std::string renamed; EditId(id, renamed))
    {
        cutscene->Id = renamed;
        for (StageMechanismDefinition& rule : next.Mechanisms)
        {
            if (rule.ActionType == StageMechanismDefinition::Action::PlayCutscene && rule.TargetId == id)
            {
                rule.TargetId = renamed;
            }
        }
        if (Apply(editor, next)) editor.Select(Kind::Cutscene, renamed);
        return;
    }
    bool isChanged = ImGui::Checkbox("Skippable", &cutscene->IsSkippable);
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
        isChanged |= DrawStep(next, steps[index]);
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
    const std::string door = FirstDoor(next);
    ImGui::BeginDisabled(door.empty());
    if (ImGui::Button("Add open door"))
    {
        steps.push_back({.Type = StageCutsceneStep::Kind::OpenDoor, .DoorId = door});
        isChanged = true;
    }
    ImGui::EndDisabled();
    const auto opened = std::find_if(steps.rbegin(), steps.rend(),
        [](const StageCutsceneStep& step) { return step.Type == StageCutsceneStep::Kind::OpenDoor; });
    ImGui::SameLine();
    ImGui::BeginDisabled(opened == steps.rend());
    if (ImGui::Button("Add wait for door") && opened != steps.rend())
    {
        const std::string target = opened->DoorId;
        steps.push_back({.Type = StageCutsceneStep::Kind::WaitForDoor, .DoorId = target});
        isChanged = true;
    }
    ImGui::EndDisabled();
    if (isChanged)
    {
        Apply(editor, next);
        return;
    }
    SceneDefinition removed = editor.GetDefinition();
    std::erase_if(removed.Cutscenes, [&id](const StageCutsceneDefinition& item) { return item.Id == id; });
    DeleteButton(editor, removed);
}

bool ImGui_StageMechanisms::DrawDoor(SceneObjectDefinition& object, SceneEditor& editor)
{
    StageDoorDefinition* door = &*object.Door;
    ImGui::SeparatorText("Opening");
    bool isChanged = ImGui::DragFloat("Open seconds", &door->OpenSeconds, 0.01f, 0.01f, 30.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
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
            if (effect[0] == '\0')
            {
                door->SmokeEffect.clear();
                isChanged = true;
            }
            else if (!ParticleEffectLoader::Load(effect.data(), data, error)) editor.SetMessage(error);
            else if (!data.IsLooping) editor.SetMessage("Smoke effect must be a looping effect.");
            else
            {
                door->SmokeEffect = effect.data();
                if (door->SmokePositions.empty()) door->SmokePositions.push_back(object.InitialTransform.GetPosition());
                isChanged = true;
            }
        }
        ImGui::SetItemTooltip("Looping particle effect name. Press Enter to apply.");
        for (std::size_t index = 0; index < door->SmokePositions.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            isChanged |= ImGui::DragFloat3("Smoke position", &door->SmokePositions[index].x, 0.05f);
            ImGui::SameLine();
            if (ImGui::SmallButton("Remove") && (door->SmokePositions.size() > 1 || door->SmokeEffect.empty()))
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
            door->SmokePositions.push_back(object.InitialTransform.GetPosition());
            isChanged = true;
        }
        ImGui::TreePop();
    }
    return isChanged;
}

void ImGui_StageMechanisms::DrawPlatformConversion(SceneEditor& editor, const SceneObjectDefinition& object)
{
    if (!ImGui::Button("Make this a door")) return;

    SceneObjectDefinition door = object;
    door.Type = SceneObjectType::StageDoor;
    const Vector3& rotation = object.InitialTransform.GetRotation();
    const auto turn = DirectX::SimpleMath::Matrix::CreateFromYawPitchRoll(rotation.y, rotation.x, rotation.z);
    const Vector3 size = object.Size * object.InitialTransform.GetScale();
    const float worldHeight = std::abs(turn._12) * size.x + std::abs(turn._22) * size.y + std::abs(turn._32) * size.z;
    door.Door = StageDoorDefinition{.OpenSeconds = 1.0f, .DropDistance = worldHeight};
    std::string error;
    editor.UpdateObject(door, error);
    editor.SetMessage(error);
}
