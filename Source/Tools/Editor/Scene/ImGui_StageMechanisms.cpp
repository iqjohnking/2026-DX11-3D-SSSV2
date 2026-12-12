#include "Tools/Editor/Scene/ImGui_StageMechanisms.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>

#include "Camera/CameraManager.h"
#include "Cutscene/CutsceneLoader.h"
#include "File/AssetPath.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Scene/SceneManager.h"
#include "Scene/SceneBase.h"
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
        return object.IsActive && IsEnemyType(object.Type);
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

    bool IsSummonedEnemy(const SceneObjectDefinition& object)
    {
        return IsActiveEnemy(object) && object.IsSummoned;
    }

    std::string FirstObject(const SceneDefinition& definition, bool (*isWanted)(const SceneObjectDefinition&))
    {
        const auto found = std::find_if(definition.Objects.begin(), definition.Objects.end(), isWanted);
        return found == definition.Objects.end() ? std::string{} : found->Id;
    }

    // 条件に合う物件を勾選で選ぶ。最後の一つは外せない。変えたら true。
    bool EditObjectList(const SceneDefinition& definition, bool (*isListed)(const SceneObjectDefinition&), std::vector<std::string>& ids)
    {
        bool isChanged = false;
        for (const SceneObjectDefinition& object : definition.Objects)
        {
            if (!isListed(object)) continue;

            const auto found = std::find(ids.begin(), ids.end(), object.Id);
            bool isSelected = found != ids.end();
            if (!ImGui::Checkbox(object.Id.c_str(), &isSelected)) continue;

            if (isSelected)
            {
                ids.push_back(object.Id);
                isChanged = true;
            }
            else if (ids.size() > 1)
            {
                ids.erase(found);
                isChanged = true;
            }
        }
        return isChanged;
    }

    bool IsActiveCheckpoint(const SceneObjectDefinition& object)
    {
        return object.IsActive && object.Type == SceneObjectType::Checkpoint;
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
            for (const std::string& cutscene : ImGui_StageMechanisms::ListCutscenes())
            {
                if (ImGui::Selectable(cutscene.c_str(), cutscene == id))
                {
                    id = cutscene;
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

    // 入力中は反映せず、Enter で確定した文字列を返す。
    bool EditName(const char* label, std::string& value)
    {
        std::array<char, 256> buffer{};
        std::snprintf(buffer.data(), buffer.size(), "%s", value.c_str());
        if (!ImGui::InputText(label, buffer.data(), buffer.size(), ImGuiInputTextFlags_EnterReturnsTrue)) return false;
        value = buffer.data();
        return true;
    }

    // 選んだ演出ファイルの下書き。保存するまでファイルは変わらない。
    struct CutsceneDraft
    {
        std::string Id;
        bool IsLoaded = false;
        CutsceneDefinition Saved;
        CutsceneDefinition Definition;
    };
    CutsceneDraft s_Draft;

    // 並びの末尾の少し後を、新しい項目の開始にする。
    template<typename T>
    float NextStart(const std::vector<T>& items, float duration)
    {
        return items.empty() ? 0.0f : std::min(duration, items.back().Start + 1.0f);
    }

    // 各行の先頭に開始秒と削除を置く。削除したら true。
    bool DrawRowHeader(float& start, float duration)
    {
        ImGui::SetNextItemWidth(90.0f);
        ImGui::DragFloat("Start", &start, 0.01f, 0.0f, duration, "%.2f s", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SameLine();
        return ImGui::SmallButton("Remove");
    }

    void DrawShots(SceneEditor& editor, CutsceneDefinition& cutscene)
    {
        ImGui::SeparatorText("Camera");
        for (std::size_t index = 0; index < cutscene.Shots.size(); ++index)
        {
            CutsceneShot& shot = cutscene.Shots[index];
            ImGui::PushID(static_cast<int>(index));
            // 鏡頭の長さは持たず、次に始まる鏡頭（無ければ全体の終わり）までになる。
            float end = cutscene.DurationSeconds;
            for (std::size_t other = 0; other < cutscene.Shots.size(); ++other)
            {
                const float start = cutscene.Shots[other].Start;
                if (start > shot.Start || (start == shot.Start && other > index)) end = std::min(end, start);
            }
            const float seconds = std::max(end - shot.Start, 0.0f);
            const float moving = std::min(shot.BlendSeconds, seconds);
            ImGui::Text("Shot %zu: %.2f - %.2f s (lasts %.2f: moving %.2f, holding %.2f)",
                index + 1, shot.Start, end, seconds, moving, seconds - moving);
            if (DrawRowHeader(shot.Start, cutscene.DurationSeconds))
            {
                cutscene.Shots.erase(cutscene.Shots.begin() + static_cast<std::ptrdiff_t>(index));
                ImGui::PopID();
                break;
            }
            int type = static_cast<int>(shot.Type);
            if (ImGui::Combo("Shot", &type, "Fixed view\0Around the player\0Back to gameplay\0Around an enemy\0"))
            {
                shot.Type = static_cast<CutsceneShot::Kind>(type);
                if (shot.Type == CutsceneShot::Kind::Enemy && shot.EnemyId.empty()) shot.EnemyId = FirstObject(editor.GetDefinition(), IsActiveEnemy);
            }
            ImGui::DragFloat("Blend seconds", &shot.BlendSeconds, 0.01f, 0.0f, 30.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("0 cuts to the shot. Otherwise moves from the previous shot.");
            if (shot.Type != CutsceneShot::Kind::Gameplay)
            {
                ImGui::DragFloat3("Position", &shot.Position.x, 0.05f);
                ImGui::DragFloat3("Target", &shot.Target.x, 0.05f);
                bool hasFov = shot.FovDegrees.has_value();
                if (ImGui::Checkbox("Custom FOV", &hasFov))
                {
                    const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
                    shot.FovDegrees.reset();
                    if (hasFov && cameras) shot.FovDegrees = DirectX::XMConvertToDegrees(cameras->GetCamera().GetFieldOfView());
                }
                ImGui::SetItemTooltip("Off keeps the field of view used before the cutscene.");
                if (shot.FovDegrees)
                {
                    ImGui::SliderFloat("FOV", &*shot.FovDegrees, 10.0f, 120.0f, "%.1f deg", ImGuiSliderFlags_AlwaysClamp);
                }
                ImGui::DragFloat("Tilt", &shot.RollDegrees, 0.2f, -360.0f, 360.0f, "%.1f deg", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("Positive tilts the camera to the left.");
            }
            if (shot.Type == CutsceneShot::Kind::Player)
            {
                ImGui::TextDisabled("Offsets from the player when the cutscene starts (+Z is forward).");
            }
            if (shot.Type == CutsceneShot::Kind::Enemy)
            {
                if (ImGui::BeginCombo("Enemy", shot.EnemyId.c_str()))
                {
                    for (const SceneObjectDefinition& object : editor.GetDefinition().Objects)
                    {
                        if (IsActiveEnemy(object) && ImGui::Selectable(object.Id.c_str(), object.Id == shot.EnemyId)) shot.EnemyId = object.Id;
                    }
                    ImGui::EndCombo();
                }
                ImGui::TextDisabled("Offsets from the enemy when the cutscene starts (-Z is its front).");
            }
            if (shot.Type == CutsceneShot::Kind::Gameplay)
            {
                ImGui::Checkbox("Behind the player", &shot.IsBehindPlayer);
                ImGui::SetItemTooltip("On ends behind the player. Off keeps the direction of the previous shot.");
            }
            if (shot.Type == CutsceneShot::Kind::View && ImGui::Button("Use current view"))
            {
                GetCurrentView(shot.Position, shot.Target);
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        if (ImGui::Button("Add fixed view"))
        {
            CutsceneShot shot{.Start = NextStart(cutscene.Shots, cutscene.DurationSeconds), .BlendSeconds = 0.75f};
            GetCurrentView(shot.Position, shot.Target);
            cutscene.Shots.push_back(shot);
        }
        ImGui::SetItemTooltip("Adds the view shown now. Fly there with the F1 editor camera first.");
        ImGui::SameLine();
        if (ImGui::Button("Add back to gameplay"))
        {
            cutscene.Shots.push_back({.Start = NextStart(cutscene.Shots, cutscene.DurationSeconds), .BlendSeconds = 0.75f,
                .Type = CutsceneShot::Kind::Gameplay});
        }
    }

    void DrawFades(CutsceneDefinition& cutscene)
    {
        ImGui::SeparatorText("Screen fade");
        for (std::size_t index = 0; index < cutscene.Fades.size(); ++index)
        {
            CutsceneFade& fade = cutscene.Fades[index];
            ImGui::PushID(static_cast<int>(index));
            if (DrawRowHeader(fade.Start, cutscene.DurationSeconds))
            {
                cutscene.Fades.erase(cutscene.Fades.begin() + static_cast<std::ptrdiff_t>(index));
                ImGui::PopID();
                break;
            }
            ImGui::DragFloat("Seconds", &fade.Seconds, 0.01f, 0.0f, 30.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat("Darkness", &fade.Alpha, 0.0f, 1.0f, "%.2f");
            ImGui::Separator();
            ImGui::PopID();
        }
        if (ImGui::Button("Add fade"))
        {
            cutscene.Fades.push_back({.Start = NextStart(cutscene.Fades, cutscene.DurationSeconds), .Seconds = 0.5f, .Alpha = 1.0f});
        }
    }

    void DrawEvents(SceneEditor& editor, CutsceneDefinition& cutscene)
    {
        ImGui::SeparatorText("Events");
        constexpr const char* names[] = {"Open door", "Player victory pose", "Play sound", "BGM volume", "Summon enemies", "Show banner",
            "Camera shake", "Enemy animation", "Change BGM", "Radial blur"};
        for (std::size_t index = 0; index < cutscene.Events.size(); ++index)
        {
            CutsceneEvent& event = cutscene.Events[index];
            ImGui::PushID(static_cast<int>(index));
            if (DrawRowHeader(event.Start, cutscene.DurationSeconds))
            {
                cutscene.Events.erase(cutscene.Events.begin() + static_cast<std::ptrdiff_t>(index));
                ImGui::PopID();
                break;
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(names[static_cast<int>(event.Type)]);
            switch (event.Type)
            {
            case CutsceneEvent::Kind::OpenDoor:
                SelectTarget("Door", editor.GetDefinition(), true, event.Name);
                ImGui::TextDisabled("Leave time for the door's open seconds before going back to gameplay.");
                break;
            case CutsceneEvent::Kind::PlayerVictory:
                EditName("Animation", event.Name);
                ImGui::DragFloat("Blend seconds", &event.Value, 0.01f, 0.0f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::DragFloat("Speed", &event.Speed, 0.01f, 0.05f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                break;
            case CutsceneEvent::Kind::PlaySound:
                EditName("Sound", event.Name);
                ImGui::SetItemTooltip("Non-looping SE name in sounds.json. Press Enter to apply.");
                break;
            case CutsceneEvent::Kind::BgmDucking:
                ImGui::SliderFloat("BGM volume", &event.Value, 0.0f, 1.0f, "%.2f");
                break;
            case CutsceneEvent::Kind::SummonEnemies:
                EditObjectList(editor.GetDefinition(), IsSummonedEnemy, event.Targets);
                ImGui::TextDisabled("Appears instantly. Place enemies in the air to drop them in.");
                break;
            case CutsceneEvent::Kind::ShowBanner:
                EditName("Banner", event.Name);
                ImGui::SetItemTooltip("Banner name in game_ui.json banners. Press Enter to apply. Its motion timing is set there.");
                break;
            case CutsceneEvent::Kind::CameraShake:
                ImGui::DragFloat("Degrees", &event.Value, 0.05f, 0.1f, 30.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::DragFloat("Seconds", &event.Seconds, 0.01f, 0.05f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::DragFloat("Cycles", &event.Cycles, 0.1f, 0.0f, 20.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::TextDisabled("Shakes up and down, fading out.");
                break;
            case CutsceneEvent::Kind::EnemyAnimation:
                EditObjectList(editor.GetDefinition(), IsActiveEnemy, event.Targets);
                EditName("Animation", event.Name);
                ImGui::SetItemTooltip("Non-looping name in enemy_robot_animations.json, e.g. ElectricDischarge. Press Enter to apply.");
                break;
            case CutsceneEvent::Kind::ChangeBgm:
                EditName("BGM", event.Name);
                ImGui::SetItemTooltip("BGM name in sounds.json. Keeps playing after the cutscene. Press Enter to apply.");
                break;
            case CutsceneEvent::Kind::RadialBlur:
                ImGui::SliderFloat("Strength", &event.Value, 0.01f, 0.5f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::DragFloat("Seconds", &event.Seconds, 0.01f, 0.05f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::TextDisabled("Strongest at the start, then fades out.");
                break;
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        const float start = NextStart(cutscene.Events, cutscene.DurationSeconds);
        const std::string door = FirstDoor(editor.GetDefinition());
        ImGui::BeginDisabled(door.empty());
        if (ImGui::Button("Add open door"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::OpenDoor, .Name = door});
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Add sound"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::PlaySound});
        }
        ImGui::SameLine();
        const std::string summoned = FirstObject(editor.GetDefinition(), IsSummonedEnemy);
        ImGui::BeginDisabled(summoned.empty());
        if (ImGui::Button("Add summon"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::SummonEnemies, .Targets = {summoned}});
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Needs an enemy marked \"Wait for summon\".");
        ImGui::SameLine();
        if (ImGui::Button("Add BGM volume"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::BgmDucking, .Value = 0.5f});
        }
        ImGui::SameLine();
        if (ImGui::Button("Add banner"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::ShowBanner, .Name = "ready"});
        }
        if (ImGui::Button("Add camera shake"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::CameraShake, .Value = 2.0f, .Seconds = 0.5f, .Cycles = 4.0f});
        }
        ImGui::SameLine();
        const std::string enemy = FirstObject(editor.GetDefinition(), IsActiveEnemy);
        ImGui::BeginDisabled(enemy.empty());
        if (ImGui::Button("Add enemy animation"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::EnemyAnimation, .Name = "ElectricDischarge", .Targets = {enemy}});
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Add BGM change"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::ChangeBgm, .Name = "Bgm"});
        }
        ImGui::SameLine();
        if (ImGui::Button("Add radial blur"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::RadialBlur, .Value = 0.1f, .Seconds = 0.8f});
        }
        ImGui::BeginDisabled(!cutscene.IsResultKept);
        if (ImGui::Button("Add victory pose"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::PlayerVictory, .Name = "CombatIdle", .Value = 0.3f});
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Only for cutscenes that keep their result when finished.");
    }
}

// ===== 追加 =====

void ImGui_StageMechanisms::AddRule(SceneEditor& editor)
{
    SceneDefinition next = editor.GetDefinition();
    const std::string door = FirstDoor(next);
    const std::vector<std::string> cutscenes = ListCutscenes();
    if (door.empty() && cutscenes.empty())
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
        rule.TargetId = cutscenes.front();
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
    const std::vector<std::string> existing = ListCutscenes();
    CutsceneDefinition cutscene;
    cutscene.Id = MakeId("cutscene_", [&existing](const std::string& id) { return std::find(existing.begin(), existing.end(), id) != existing.end(); });
    cutscene.DurationSeconds = 2.0f;
    CutsceneShot view{.BlendSeconds = 0.75f};
    GetCurrentView(view.Position, view.Target);
    cutscene.Shots = {view, {.Start = 1.25f, .BlendSeconds = 0.75f, .Type = CutsceneShot::Kind::Gameplay}};
    std::string error;
    if (!CutsceneLoader::Save(cutscene, error))
    {
        editor.SetMessage(error);
        return;
    }
    editor.Select(Kind::Cutscene, cutscene.Id);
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
    using Condition = StageMechanismDefinition::Condition;
    using Action = StageMechanismDefinition::Action;
    if (ImGui::Combo("Condition", &condition, "Defeat a number of enemies\0Defeat specific enemies\0Player reaches a checkpoint\0"))
    {
        rule->ConditionType = static_cast<Condition>(condition);
        rule->EnemyCount = 1;
        rule->EnemyIds.clear();
        rule->CheckpointId.clear();
        if (rule->ConditionType == Condition::DefeatEnemies)
        {
            if (const std::string enemy = FirstObject(next, IsActiveEnemy); !enemy.empty()) rule->EnemyIds = {enemy};
        }
        else if (rule->ConditionType == Condition::ReachCheckpoint)
        {
            rule->CheckpointId = FirstObject(next, IsActiveCheckpoint);
        }
        isChanged = true;
    }
    switch (rule->ConditionType)
    {
    case Condition::DefeatCount:
    {
        int count = rule->EnemyCount;
        if (ImGui::InputInt("Enemies to defeat", &count, 1, 5, ImGuiInputTextFlags_EnterReturnsTrue) && count > 0 && count != rule->EnemyCount)
        {
            rule->EnemyCount = count;
            isChanged = true;
        }
        break;
    }
    case Condition::DefeatEnemies:
        isChanged |= EditObjectList(next, IsActiveEnemy, rule->EnemyIds);
        break;
    case Condition::ReachCheckpoint:
        if (ImGui::BeginCombo("Checkpoint", rule->CheckpointId.c_str()))
        {
            for (const SceneObjectDefinition& object : next.Objects)
            {
                if (IsActiveCheckpoint(object) && ImGui::Selectable(object.Id.c_str(), object.Id == rule->CheckpointId))
                {
                    rule->CheckpointId = object.Id;
                    isChanged = true;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("Add a Checkpoint object first. It is invisible in play; show it with F2 Triggers.");
        break;
    }
    int action = static_cast<int>(rule->ActionType);
    if (ImGui::Combo("Action", &action, "Open door\0Play cutscene\0Summon enemies\0Win the stage\0"))
    {
        rule->ActionType = static_cast<Action>(action);
        rule->TargetId.clear();
        rule->SummonIds.clear();
        if (rule->ActionType == Action::OpenDoor) rule->TargetId = FirstDoor(next);
        if (rule->ActionType == Action::PlayCutscene && !ListCutscenes().empty()) rule->TargetId = ListCutscenes().front();
        if (rule->ActionType == Action::SummonEnemies)
        {
            if (const std::string enemy = FirstObject(next, IsSummonedEnemy); !enemy.empty()) rule->SummonIds = {enemy};
        }
        isChanged = true;
    }
    if (rule->ActionType == Action::SummonEnemies)
    {
        ImGui::TextDisabled("Enemies marked \"Wait for summon\":");
        isChanged |= EditObjectList(next, IsSummonedEnemy, rule->SummonIds);
    }
    else if (rule->ActionType == Action::Victory)
    {
        ImGui::TextDisabled("Plays the victory cutscene, same as touching a goal.");
    }
    else
    {
        isChanged |= SelectTarget("Target", next, rule->ActionType == Action::OpenDoor, rule->TargetId);
    }
    if (isChanged)
    {
        Apply(editor, next);
        return;
    }
    std::erase_if(next.Mechanisms, [&id](const StageMechanismDefinition& item) { return item.Id == id; });
    DeleteButton(editor, next);
}

std::vector<std::string> ImGui_StageMechanisms::ListCutscenes()
{
    std::vector<std::string> ids;
    std::string resolved, message;
    if (!AssetPath::Resolve("assets/cutscene", resolved, message)) return ids;

    std::error_code error;
    std::filesystem::directory_iterator files(std::filesystem::path(std::u8string(resolved.begin(), resolved.end())), error);
    for (const std::filesystem::directory_iterator end; !error && files != end; files.increment(error))
    {
        if (!files->is_regular_file(error) || files->path().extension() != L".json") continue;
        const std::u8string stem = files->path().stem().u8string();
        ids.emplace_back(stem.begin(), stem.end());
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

void ImGui_StageMechanisms::DrawCutscene(SceneEditor& editor)
{
    const std::string id = editor.GetSelection().Id;
    if (s_Draft.Id != id)
    {
        s_Draft = {.Id = id};
        std::string error;
        s_Draft.IsLoaded = CutsceneLoader::Load(id, s_Draft.Saved, error);
        s_Draft.Definition = s_Draft.Saved;
        editor.SetMessage(error);
    }
    ImGui::Text("assets/cutscene/%s.json", id.c_str());
    if (!s_Draft.IsLoaded)
    {
        if (ImGui::Button("Reload")) s_Draft.Id.clear();
        return;
    }
    CutsceneDefinition& cutscene = s_Draft.Definition;
    ImGui::Checkbox("Skippable", &cutscene.IsSkippable);
    ImGui::DragFloat("Total seconds", &cutscene.DurationSeconds, 0.01f, 0.1f, 600.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("The cutscene always runs this long. Every start time must fit inside it.");
    EditName("Music", cutscene.Music);
    ImGui::SetItemTooltip("BGM name in sounds.json. When set, the timeline follows the music position. Empty uses real time.");
    int finish = cutscene.IsResultKept ? 1 : 0;
    if (ImGui::Combo("When finished", &finish, "Back to gameplay\0Keep the last state (victory)\0"))
    {
        cutscene.IsResultKept = finish == 1;
    }
    DrawShots(editor, cutscene);
    DrawFades(cutscene);
    DrawEvents(editor, cutscene);

    ImGui::SeparatorText("File");
    if (ImGui::Button("Save"))
    {
        std::string error;
        if (CutsceneLoader::Save(cutscene, error))
        {
            if (SceneBase* scene = SceneManager::GetInstance()->GetCurrentScene()) scene->OnCutsceneSaved(cutscene);
            // 読み直して、保存した並び（開始秒の順）を表示する。
            s_Draft.Id.clear();
            error = "Saved assets/cutscene/" + id + ".json";
        }
        editor.SetMessage(error);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(cutscene == s_Draft.Saved);
    if (ImGui::Button("Revert")) s_Draft.Id.clear();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Play"))
    {
        SceneBase* scene = SceneManager::GetInstance()->GetCurrentScene();
        editor.SetMessage(scene && scene->PreviewCutscene(cutscene) ? std::string{} :
            "Could not play: needs normal play with the F1 editor camera off.");
    }
    ImGui::SetItemTooltip("Plays the draft, unsaved changes included. Doors it opens stay open.");
    if (cutscene != s_Draft.Saved)
    {
        ImGui::SameLine();
        ImGui::TextDisabled("Unsaved changes");
    }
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
