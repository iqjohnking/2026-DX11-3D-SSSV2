#include "Tools/Editor/Scene/ImGui_StageMechanisms.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include "Camera/CameraManager.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"
#include "Object/Character/Lucian/Action/LucianActionTable.h"
#include "Object/Character/PlayableCharacterBase.h"
#include "Object/Character/VictoryAnimationSettings.h"
#include "Cutscene/CutsceneLoader.h"
#include "File/AssetPath.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Object/ObjectBase.h"
#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Scene/Definition/SceneDefinitionLoader.h"
#include "Scene/SceneManager.h"
#include "Scene/SceneBase.h"
#include "Scene/Stage/StageMechanismController.h"
#include "Tools/Editor/Character/ImGui_CharacterEvents.h"
#include "Tools/Editor/Scene/ImGui_SceneEditor.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_NamedList.h"
#include "Tools/ImGui_SettingsBar.h"
#include "Tools/ImGui_ToolLayout.h"

using DirectX::SimpleMath::Vector3;

namespace
{
    using Kind = EditorSelection::Kind;

    // ----- 共通の部品 -----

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
        for (auto it = ids.begin(); it != ids.end();)
        {
            const auto* object = definition.FindObject(*it);
            if ((!object || !isListed(*object)) && ImGui::Button(("Remove invalid target #" + *it).c_str()))
            {
                it = ids.erase(it);
                isChanged = true;
                continue;
            }
            ++it;
        }
        for (const SceneObjectDefinition& object : definition.Objects)
        {
            if (!isListed(object)) continue;

            const auto found = std::find(ids.begin(), ids.end(), object.Id);
            bool isSelected = found != ids.end();
            const auto label = object.Label() + "  " + ImGui_SceneEditor::ObjectTypeName(object.Type);
            if (!ImGui::Checkbox(label.c_str(), &isSelected)) continue;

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

    std::string ObjectLabel(const SceneDefinition& stage, const std::string& id)
    {
        if (const auto* object = stage.FindObject(id)) return object->Label();
        return "Choose object...";
    }

    bool SelectTarget(const char* label, const SceneDefinition& definition, bool isDoor, std::string& id)
    {
        const std::string preview = isDoor ? ObjectLabel(definition, id) : id;
        if (!ImGui_SceneEditor::BeginSearchCombo(label, preview.c_str())) return false;

        bool isChanged = false;
        if (isDoor)
        {
            for (const SceneObjectDefinition& object : definition.Objects)
            {
                if (IsActiveDoor(object) && ImGui_SceneEditor::SearchItem(object.Label().c_str(), object.Id == id))
                {
                    id = object.Id;
                    isChanged = true;
                }
            }
        }
        else
        {
            for (const std::string& cutscene : ImGui_StageMechanisms::ListCutscenes(definition))
            {
                if (ImGui_SceneEditor::SearchItem(cutscene.c_str(), cutscene == id))
                {
                    id = cutscene;
                    isChanged = true;
                }
            }
        }
        ImGui_SceneEditor::EndSearchCombo();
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

    // ----- 演出の編集稿と保存 -----

    // 開いた演出ファイルごとの下書き。保存するまでファイルは変わらない。別の演出へ切り替えても残る。
    struct CutsceneDraft
    {
        bool IsLoaded = false;
        bool HasWorldCoordinates = false;
        std::string CopySource;
        std::map<std::string, std::string> SourceTargets;
        CutsceneDefinition Saved;
        CutsceneDefinition Definition;
    };
    std::map<std::string, CutsceneDraft> s_Drafts;
    std::string s_SelectedCutscene;
    std::string s_SelectedStage;
    std::string s_CutsceneMessage;
    bool s_IsCutsceneFocusRequested = false;

    // 程式から名前で直接再生する演出。StageController（開場・ゴールに触れた勝利）と DesertTitleScene が読む。
    constexpr std::array<const char*, 2> kAutomaticCutscenes = {"stage_intro", "victory"};
    constexpr const char* kTitleCutscene = "title";

    struct CutsceneNames
    {
        std::vector<std::string> Ids;

        // Windows では大文字と小文字が違っても同じファイルを指す。
        bool contains(const std::string& name) const
        {
            return std::any_of(Ids.begin(), Ids.end(), [&](const std::string& id) { return _stricmp(id.c_str(), name.c_str()) == 0; });
        }
    };
    constexpr const char* kNewCutsceneName = "NewCutscene";
    ImGui_NamedList::State s_CutsceneList;

    CutsceneNames GetCutsceneNames(const SceneDefinition& stage)
    {
        CutsceneNames names{ImGui_StageMechanisms::ListCutscenes(stage)};
        std::sort(names.Ids.begin(), names.Ids.end(), [](const std::string& a, const std::string& b)
        {
            return _stricmp(a.c_str(), b.c_str()) < 0;
        });
        return names;
    }

    // 主役だけはステージごとの PlayerId で決まる。ほかは同じ番号を比較し、自動では置換しない。
    std::string TargetLabel(const SceneDefinition& stage, const std::string& id)
    {
        const auto& key = id.empty() ? stage.PlayerId : id;
        if (const auto* object = stage.FindObject(key))
        {
            return object->Label() + "  " + ImGui_SceneEditor::ObjectTypeName(object->Type);
        }
        const auto marker = stage.Markers.find(key);
        if (marker != stage.Markers.end()) return marker->second.Name + "  #" + key + "  Marker";
        return "Missing #" + key;
    }

    void CollectCopyTargets(CutsceneDraft& draft, const SceneDefinition& source, const CutsceneDefinition& clip)
    {
        draft.CopySource = CutsceneLoader::Path(source, clip.Id);
        draft.SourceTargets.clear();
        draft.HasWorldCoordinates = false;
        const auto add = [&](const std::string& id)
        {
            draft.SourceTargets.try_emplace(id, TargetLabel(source, id));
        };
        for (const auto& shot : clip.Shots)
        {
            if (shot.Type == CutsceneShot::Kind::View && shot.MarkerId.empty())
            {
                draft.HasWorldCoordinates = true;
            }
            if (shot.Type == CutsceneShot::Kind::Enemy)
            {
                add(shot.EnemyId);
            }
            if (shot.Type == CutsceneShot::Kind::Player || shot.Type == CutsceneShot::Kind::FollowPlayer ||
                shot.Type == CutsceneShot::Kind::Gameplay)
            {
                add({});
            }
            if (!shot.MarkerId.empty())
            {
                add(shot.MarkerId);
            }
        }
        using Event = CutsceneEvent::Kind;
        for (const auto& event : clip.Events)
        {
            if ((event.Type == Event::PlaceCharacter || event.Type == Event::PlayEffect) && event.MarkerId.empty())
            {
                draft.HasWorldCoordinates = true;
            }
            for (const auto& id : event.Targets)
            {
                add(id);
            }
            if (event.Type == Event::OpenDoor || event.Type == Event::CloseDoor)
            {
                add(event.Name);
            }
            if (event.Type == Event::PlayerAction || event.Type == Event::PlayerVictory ||
                (event.Type == Event::PlaceCharacter && event.Targets.empty()))
            {
                add({});
            }
            if (!event.MarkerId.empty())
            {
                add(event.MarkerId);
            }
        }
        if (clip.WaitForLanding)
        {
            add(clip.WaitForLanding->EnemyId);
            const auto& fallback = clip.WaitForLanding->Fallback;
            if (fallback && fallback->MarkerId.empty())
            {
                draft.HasWorldCoordinates = true;
            }
            if (fallback && !fallback->MarkerId.empty())
            {
                add(fallback->MarkerId);
            }
        }
        for (const auto& pose : clip.FinalPoses)
        {
            add(pose.EnemyId);
            draft.HasWorldCoordinates |= pose.Transform.MarkerId.empty();
            if (!pose.Transform.MarkerId.empty())
            {
                add(pose.Transform.MarkerId);
            }
        }
    }

    CutsceneDraft& GetDraft(const SceneDefinition& stage, const std::string& id)
    {
        const auto [found, isNew] = s_Drafts.try_emplace(CutsceneLoader::Path(stage, id));
        if (isNew)
        {
            std::string error;
            found->second.IsLoaded = CutsceneLoader::Load(stage, id, found->second.Saved, error);
            found->second.Definition = found->second.Saved;
            if (!error.empty()) s_CutsceneMessage = error;
        }
        return found->second;
    }

    bool IsDraftModified(const CutsceneDraft& draft)
    {
        return draft.IsLoaded && draft.Definition != draft.Saved;
    }

    // 場面や配置の切り替え中は、演出と参照先が食い違うのでファイルを変えない。
    bool CanChangeFiles(const SceneEditor& editor, std::string& message)
    {
        const auto scenes = SceneManager::GetInstance();
        if (scenes && !scenes->IsChangePending() && !scenes->IsLoading() && !editor.IsStageChangePending()) return true;

        message = "Wait for the stage update to finish, then try again.";
        return false;
    }

    bool SaveDraft(SceneEditor& editor, const CutsceneDefinition& draft, std::string& message)
    {
        const auto& stage = editor.GetDefinition();
        if (!CanChangeFiles(editor, message) || !editor.SaveCutscene(draft, message)) return false;
        if (SceneBase* scene = SceneManager::GetInstance()->GetCurrentScene())
        {
            scene->OnCutsceneSaved(draft);
        }
        const std::string path = CutsceneLoader::Path(stage, draft.Id);
        message = "Saved " + path;
        s_Drafts.erase(path);
        return true;
    }

    bool CreateCutscene(const SceneDefinition& stage, const std::string& id, std::string& message)
    {
        CutsceneDefinition cutscene;
        cutscene.Id = id;
        cutscene.DurationSeconds = 2.0f;
        CutsceneShot view{.BlendSeconds = 0.75f};
        GetCurrentView(view.Position, view.Target);
        cutscene.Shots = {view, {.Start = 1.25f, .BlendSeconds = 0.75f, .Type = CutsceneShot::Kind::Gameplay}};
        if (!CutsceneLoader::Save(stage, cutscene, message)) return false;
        const std::string path = CutsceneLoader::Path(stage, id);
        message = "Saved " + path;
        s_Drafts.erase(path);
        return true;
    }

    // ファイル名と規則を変え、開いている下書きは未保存の内容ごと新しい名前へ移す。
    bool RenameCutscene(SceneEditor& editor, const std::string& id, const std::string& newId, std::string& message)
    {
        if (!editor.RenameCutscene(id, newId, message)) return false;
        const auto& stage = editor.GetDefinition();
        const std::string newPath = CutsceneLoader::Path(stage, newId);
        s_Drafts.erase(newPath);
        if (auto draft = s_Drafts.extract(CutsceneLoader::Path(stage, id)); !draft.empty())
        {
            draft.key() = newPath;
            draft.mapped().Saved.Id = draft.mapped().Definition.Id = newId;
            s_Drafts.insert(std::move(draft));
        }
        SceneBase* scene = SceneManager::GetInstance()->GetCurrentScene();
        if (scene && scene->GetSourcePath() == editor.GetSourcePath())
        {
            scene->OnCutsceneRenamed(id, newId);
        }
        return true;
    }

    // 一覧で確定した操作を、その場でファイルへ行う。失敗したら何も変えず、理由を s_CutsceneMessage に残す。
    bool ApplyListChange(SceneEditor& editor, const NamedList::Change& change)
    {
        if (!CanChangeFiles(editor, s_CutsceneMessage)) return false;
        const auto& stage = editor.GetDefinition();
        switch (change.Type)
        {
        case NamedList::Action::Add:
            return CreateCutscene(stage, change.NewName, s_CutsceneMessage);
        case NamedList::Action::Duplicate:
        {
            // 複製も、いま画面にある未保存の内容から作る。元の下書きは残す。
            const CutsceneDraft& source = GetDraft(stage, change.Name);
            if (!source.IsLoaded) return false;
            CutsceneDefinition copy = source.Definition;
            copy.Id = change.NewName;
            return SaveDraft(editor, copy, s_CutsceneMessage);
        }
        case NamedList::Action::Rename:
            return RenameCutscene(editor, change.Name, change.NewName, s_CutsceneMessage);
        case NamedList::Action::Delete:
            if (!editor.DeleteCutscene(change.Name, s_CutsceneMessage)) return false;
            s_Drafts.erase(CutsceneLoader::Path(stage, change.Name));
            return true;
        default:
            return false;
        }
    }

    // 演出 id ごとの、この関卡で再生する規則。
    using CutsceneRules = std::map<std::string, std::vector<std::string>>;
    CutsceneRules FindCutsceneRules(const SceneEditor& editor)
    {
        CutsceneRules rules;
        if (!editor.HasDefinition()) return rules;
        for (const StageMechanismDefinition& rule : editor.GetDefinition().Mechanisms)
        {
            if (rule.IsCutsceneAction()) rules[rule.TargetId].push_back(rule.Id);
        }
        return rules;
    }

    bool IsAutomaticCutscene(const std::string& id)
    {
        return std::find(kAutomaticCutscenes.begin(), kAutomaticCutscenes.end(), id) != kAutomaticCutscenes.end();
    }

    // コードが名前で直接再生する演出なら、そのファイル名。
    const char* FindCutsceneCodeUser(const std::string& id)
    {
        if (id == kTitleCutscene) return "DesertTitleScene.cpp";
        return IsAutomaticCutscene(id) ? "StageController.cpp" : nullptr;
    }

    // ----- 演出の各項目（DrawCutscenePage の分頁） -----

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

    void SelectCharacter(const SceneDefinition& stage, std::string& id, bool canSelectPlayer, bool needsGround = false)
    {
        const std::string label = id.empty() && canSelectPlayer ? "Player" : ObjectLabel(stage, id);
        if (!ImGui_SceneEditor::BeginSearchCombo("Character", label.c_str())) return;
        if (canSelectPlayer && ImGui_SceneEditor::SearchItem("Player", id.empty()))
        {
            id.clear();
        }
        for (const auto& object : stage.Objects)
        {
            if (!IsActiveEnemy(object) || (needsGround && !CutsceneLoader::CanLand(object))) continue;
            const std::string name = object.Label() + "  " + ImGui_SceneEditor::ObjectTypeName(object.Type);
            if (ImGui_SceneEditor::SearchItem(name.c_str(), id == object.Id))
            {
                id = object.Id;
            }
        }
        ImGui_SceneEditor::EndSearchCombo();
    }

    void SelectSpace(const SceneDefinition& stage, std::string& id, Vector3& position, Vector3* target, float* yaw)
    {
        const auto old = stage.Markers.find(id);
        std::string label = "World";
        if (old != stage.Markers.end())
        {
            label = old->second.Name + " #" + id;
        }
        else if (!id.empty())
        {
            label = "Missing #" + id;
        }
        if (!ImGui_SceneEditor::BeginSearchCombo("Space", label.c_str())) return;
        std::string next = id;
        if (ImGui_SceneEditor::SearchItem("World", id.empty()))
        {
            next.clear();
        }
        for (const auto& [key, marker] : stage.Markers)
        {
            if (ImGui_SceneEditor::SearchItem((marker.Name + " #" + key).c_str(), key == id))
            {
                next = key;
            }
        }
        ImGui_SceneEditor::EndSearchCombo();
        if (next == id) return;
        // コピー先で基準が見つからないときは、元の相対値をそのまま引き継ぐ。
        if (!id.empty() && old == stage.Markers.end())
        {
            id = next;
            return;
        }
        // 基準を選び直しても、ワールド上の構図は変えない。
        using DirectX::SimpleMath::Matrix;
        Matrix change = Matrix::Identity;
        if (old != stage.Markers.end())
        {
            change = old->second.World();
            if (yaw)
            {
                *yaw += old->second.YawDegrees;
            }
        }
        if (!next.empty())
        {
            const auto& marker = stage.Markers.at(next);
            change *= marker.World().Invert();
            if (yaw)
            {
                *yaw -= marker.YawDegrees;
            }
        }
        position = Vector3::Transform(position, change);
        if (target)
        {
            *target = Vector3::Transform(*target, change);
        }
        id = next;
    }

    bool ShotWorld(const CutsceneShot& shot, const SceneDefinition& stage, const SceneDefinitionApplier& objects,
        DirectX::SimpleMath::Matrix& world)
    {
        using DirectX::SimpleMath::Matrix;
        if (shot.Type == CutsceneShot::Kind::Gameplay) return false;
        if (shot.Type == CutsceneShot::Kind::View)
        {
            if (!shot.MarkerId.empty() && !stage.Markers.contains(shot.MarkerId)) return false;
            world = shot.MarkerId.empty() ? Matrix::Identity : stage.Markers.at(shot.MarkerId).World();
            return true;
        }
        const auto& id = shot.Type == CutsceneShot::Kind::Enemy ? shot.EnemyId : stage.PlayerId;
        const auto actor = objects.FindObject(id);
        if (!actor) return false;
        world = actor->GetWorldMatrix();
        if (shot.Type == CutsceneShot::Kind::FollowPlayer)
        {
            world = Matrix::CreateTranslation(actor->GetWorldPosition());
        }
        return true;
    }

    void DrawPose(const SceneDefinition& stage, CutsceneDefinition::Pose& pose)
    {
        SelectSpace(stage, pose.MarkerId, pose.Position, nullptr, &pose.YawDegrees);
        ImGui::DragFloat3("Feet position", &pose.Position.x, 0.05f);
        ImGui::DragFloat("Yaw", &pose.YawDegrees, 0.5f);
    }

    void DrawShots(CutsceneDefinition& cutscene, const SceneDefinition& stage, const SceneDefinitionApplier& objects)
    {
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
            const CutsceneShot previous = shot;
            int type = static_cast<int>(shot.Type);
            if (ImGui::Combo("Shot", &type, "Fixed view\0Around the player\0Back to gameplay\0Around an enemy\0Follow player\0"))
            {
                shot.Type = static_cast<CutsceneShot::Kind>(type);
                shot.MarkerId.clear();
                shot.IsBehindPlayer = false;
                if (shot.Type == CutsceneShot::Kind::Enemy && !stage.FindObject(shot.EnemyId))
                {
                    shot.EnemyId = FirstObject(stage, IsActiveEnemy);
                }
            }
            ImGui::DragFloat("Blend seconds", &shot.BlendSeconds, 0.01f, 0.0f, 30.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("0 cuts to the shot. Otherwise moves from the previous shot.");
            if (shot.Type != CutsceneShot::Kind::Gameplay)
            {
                if (shot.Type == CutsceneShot::Kind::View)
                {
                    SelectSpace(stage, shot.MarkerId, shot.Position, &shot.Target, nullptr);
                }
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
            if (shot.Type == CutsceneShot::Kind::FollowPlayer)
            {
                ImGui::TextDisabled("World-axis offsets from the player's current position.");
            }
            if (shot.Type == CutsceneShot::Kind::Enemy)
            {
                SelectCharacter(stage, shot.EnemyId, false);
                ImGui::TextDisabled("Offsets from the enemy when the cutscene starts (-Z is its front).");
            }
            if (shot.Type == CutsceneShot::Kind::Gameplay)
            {
                ImGui::Checkbox("Behind the player", &shot.IsBehindPlayer);
                ImGui::SetItemTooltip("On ends behind the player. Off keeps the direction of the previous shot.");
            }
            if (previous.Type != shot.Type || previous.EnemyId != shot.EnemyId)
            {
                DirectX::SimpleMath::Matrix before, after;
                if (ShotWorld(previous, stage, objects, before) && ShotWorld(shot, stage, objects, after))
                {
                    const auto change = before * after.Invert();
                    shot.Position = Vector3::Transform(previous.Position, change);
                    shot.Target = Vector3::Transform(previous.Target, change);
                }
            }
            if (shot.Type != CutsceneShot::Kind::Gameplay && ImGui::Button("Use current view"))
            {
                DirectX::SimpleMath::Matrix world;
                if (ShotWorld(shot, stage, objects, world) && GetCurrentView(shot.Position, shot.Target))
                {
                    const auto inverse = world.Invert();
                    shot.Position = Vector3::Transform(shot.Position, inverse);
                    shot.Target = Vector3::Transform(shot.Target, inverse);
                    s_CutsceneMessage.clear();
                }
                else s_CutsceneMessage = "Camera or reference object unavailable.";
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

    void DrawEvents(SceneEditor& editor, CutsceneDefinition& cutscene, const SceneDefinitionApplier& objects)
    {
        const auto& stage = editor.GetDefinition();
        const auto player = objects.GetPlayer();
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
            ImGui::TextUnformatted(event.GetTypeName());
            switch (event.Type)
            {
            case CutsceneEvent::Kind::OpenDoor:
            case CutsceneEvent::Kind::CloseDoor:
                SelectTarget("Door", stage, true, event.Name);
                ImGui::TextDisabled("Leave time for the door's open seconds before going back to gameplay.");
                break;
            case CutsceneEvent::Kind::PlayerVictory:
                if (ImGui_SceneEditor::BeginSearchCombo("Animation", event.Name.c_str()))
                {
                    for (const auto& row : LucianActionTable::kAnimations)
                    {
                        if (!player || !player->CanBeginVictory({row.Name, event.Value, event.Speed})) continue;
                        if (ImGui_SceneEditor::SearchItem(row.Name, event.Name == row.Name))
                        {
                            event.Name = row.Name;
                        }
                    }
                    ImGui_SceneEditor::EndSearchCombo();
                }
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
                EditObjectList(stage, IsSummonedEnemy, event.Targets);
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
                if (EditObjectList(stage, IsActiveEnemy, event.Targets))
                {
                    event.Name.clear();
                }
                if (ImGui_SceneEditor::BeginSearchCombo("Animation", event.Name.empty() ? "Choose animation..." : event.Name.c_str()))
                {
                    for (const auto& [key, state] : kEnemyRobotAnimationNames)
                    {
                        const bool canPlay = std::ranges::all_of(event.Targets, [&](const std::string& id)
                        {
                            const auto actor = std::dynamic_pointer_cast<EnemyRobotBase>(objects.FindObject(id));
                            const auto* object = stage.FindObject(id);
                            return object && CutsceneLoader::SupportsAnimation(*object, state) && actor && actor->CanPlayPresentationAnimation(state);
                        });
                        if (canPlay && !event.Targets.empty() && ImGui_SceneEditor::SearchItem(key.data(), key == event.Name))
                        {
                            event.Name = key;
                        }
                    }
                    ImGui_SceneEditor::EndSearchCombo();
                }
                ImGui::SetItemTooltip("Animation only. Does not execute an attack.");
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
            case CutsceneEvent::Kind::WorldSpeed:
                ImGui::SliderFloat("Speed", &event.Value, 0.01f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("Characters and effects run at this speed until the next World speed. The camera and start times do not slow down.");
                break;
            case CutsceneEvent::Kind::PlaceCharacter:
                {
                    std::string id = event.Targets.empty() ? "" : event.Targets.front();
                    SelectCharacter(stage, id, true);
                    event.Targets.clear();
                    if (!id.empty())
                    {
                        event.Targets.push_back(id);
                    }
                }
                SelectSpace(stage, event.MarkerId, event.Position, nullptr, &event.YawDegrees);
                ImGui::DragFloat3("Feet position", &event.Position.x, 0.05f);
                ImGui::DragFloat("Facing", &event.YawDegrees, 1.0f, -360.0f, 360.0f, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("0 faces -Z, 180 faces +Z.");
                ImGui::TextDisabled("Moves instantly and stands idle. Hide it behind a black screen or a cut.");
                break;
            case CutsceneEvent::Kind::PlayerAction:
                if (ImGui_SceneEditor::BeginSearchCombo("Action", event.Name.c_str()))
                {
                    // プレビューは保存済みの設定で作り直す。現在のキャラでも実行できるものだけを選ぶ。
                    static std::vector<std::string> s_Actions;
                    if (ImGui::IsWindowAppearing())
                    {
                        s_Actions = CutsceneLoader::ListPlayerActions(s_CutsceneMessage);
                    }
                    if (editor.GetCharacterSettingsEditor().IsActionSettingsModified)
                    {
                        ImGui::TextDisabled("Save Lucian settings to use new actions.");
                    }
                    for (const auto& name : s_Actions)
                    {
                        if (!player || !player->CanPlayPresentationAction(name)) continue;
                        if (ImGui_SceneEditor::SearchItem(name.c_str(), event.Name == name))
                        {
                            event.Name = name;
                        }
                    }
                    ImGui_SceneEditor::EndSearchCombo();
                }
                ImGui::SetItemTooltip("The action must also meet its start conditions at playback.");
                ImGui::DragFloat("Hold seconds", &event.Seconds, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("How long the button counts as held. HeavyAttack charges while held and dashes when released.");
                break;
            case CutsceneEvent::Kind::PlayEffect:
                SelectSpace(stage, event.MarkerId, event.Position, nullptr, nullptr);
                EditName("Effect", event.Name);
                ImGui::SetItemTooltip("Non-looping effect in particles.json. Press Enter to apply.");
                ImGui::DragFloat3("Position", &event.Position.x, 0.05f);
                break;
            case CutsceneEvent::Kind::ExplodeEnemies:
                EditObjectList(stage, IsActiveEnemy, event.Targets);
                ImGui::TextDisabled("They explode and are gone, also in the preview. Restart the stage to get them back.");
                break;
            case CutsceneEvent::Kind::ShowVictory:
                ImGui::TextDisabled("Shows the victory text from here on. Without it the text waits for the end.");
                break;
            }
            ImGui::Separator();
            ImGui::PopID();
        }
        if (ImGui::Button("Add event..."))
        {
            ImGui::OpenPopup("Event types");
        }
        if (!ImGui::BeginPopup("Event types")) return;
        const float start = NextStart(cutscene.Events, cutscene.DurationSeconds);
        const std::string door = FirstDoor(stage);
        const std::string enemy = FirstObject(stage, IsActiveEnemy);
        const std::string summon = FirstObject(stage, IsSummonedEnemy);
        ImGui::BeginDisabled(door.empty());
        if (ImGui::Selectable("open door"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::OpenDoor, .Name = door});
        }
        if (ImGui::Selectable("close door"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::CloseDoor, .Name = door});
        }
        ImGui::EndDisabled();
        if (ImGui::Selectable("sound"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::PlaySound});
        }
        ImGui::BeginDisabled(summon.empty());
        if (ImGui::Selectable("summon"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::SummonEnemies, .Targets = {summon}});
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Needs an enemy marked \"Wait for summon\".");
        if (ImGui::Selectable("BGM volume"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::BgmDucking, .Value = 0.5f});
        }
        if (ImGui::Selectable("banner"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::ShowBanner, .Name = "ready"});
        }
        if (ImGui::Selectable("camera shake"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::CameraShake, .Value = 2.0f, .Seconds = 0.5f, .Cycles = 4.0f});
        }
        ImGui::BeginDisabled(enemy.empty());
        if (ImGui::Selectable("enemy animation"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::EnemyAnimation, .Targets = {enemy}});
        }
        if (ImGui::Selectable("explode enemies"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::ExplodeEnemies, .Targets = {enemy}});
        }
        ImGui::EndDisabled();
        if (ImGui::Selectable("BGM change"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::ChangeBgm, .Name = "Bgm"});
        }
        if (ImGui::Selectable("radial blur"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::RadialBlur, .Value = 0.1f, .Seconds = 0.8f});
        }
        if (ImGui::Selectable("world speed"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::WorldSpeed, .Value = 0.3f});
        }
        if (ImGui::Selectable("place character"))
        {
            CutsceneEvent event{.Start = start, .Type = CutsceneEvent::Kind::PlaceCharacter};
            if (const SceneObjectDefinition* playerObject = editor.GetDefinition().FindObject(editor.GetDefinition().PlayerId))
            {
                event.Position = editor.GetDefinition().GetObjectWorldTransform(*playerObject).GetPosition();
            }
            cutscene.Events.push_back(event);
        }
        if (ImGui::Selectable("player action"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::PlayerAction, .Name = "HeavyAttack", .Seconds = 0.8f});
        }
        if (ImGui::Selectable("effect"))
        {
            CutsceneEvent event{.Start = start, .Type = CutsceneEvent::Kind::PlayEffect};
            // 最初の一回きりのエフェクトを仮に入れる。名前は上の欄で直す。
            const auto& effects = ImGui_CharacterEvents::GetEventResourceNames().LoopingByEffect;
            const auto effect = std::find_if(effects.begin(), effects.end(), [](const auto& entry) { return !entry.second; });
            if (effect != effects.end())
            {
                event.Name = effect->first;
            }
            Vector3 cameraPosition;
            GetCurrentView(cameraPosition, event.Position);
            cutscene.Events.push_back(event);
        }
        ImGui::SetItemTooltip("Starts at the point the camera looks at now.");
        ImGui::BeginDisabled(cutscene.Id == "stage_intro" || cutscene.Id == kTitleCutscene);
        if (ImGui::Selectable("victory pose"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::PlayerVictory, .Name = "CombatIdle", .Value = 0.3f});
        }
        if (ImGui::Selectable("victory text"))
        {
            cutscene.Events.push_back({.Start = start, .Type = CutsceneEvent::Kind::ShowVictory});
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Use these events with victory rules.");
        ImGui::EndPopup();
    }

    // ----- Cutscene Editor -----
    // 誰が再生するかで分ける。この関卡の規則で再生するもの、程式が毎関卡・標題で再生するもの、それ以外。
    void DrawCutsceneList(SceneEditor& editor)
    {
        const ImGui_NamedList::Rules listRules{
            .NewName = kNewCutsceneName,
            .AddNote = "Starts from the view shown now. Play it from a stage rule with Play cutscene.",
            .RenameNote = "Renames the file and updates the stage rules that play it now.",
            .DeleteNote = "The file is deleted now. This cannot be undone.",
            .FindUsers = [&editor](const std::string& id) { return editor.FindCutsceneUsers(id); },
            .FindCodeUser = FindCutsceneCodeUser,
        };
        CutsceneNames names = GetCutsceneNames(editor.GetDefinition());
        const NamedList::Change change = ImGui_NamedList::DrawButtons(s_CutsceneList, listRules, names, s_SelectedCutscene);
        const SceneDefinition& stage = editor.GetDefinition();
        if (change.Type != NamedList::Action::None)
        {
            if (ApplyListChange(editor, change))
            {
                s_SelectedCutscene = change.NewName;
            }
            // 失敗しても一覧が食い違わないよう、もう一度ファイルから読む。
            names = GetCutsceneNames(stage);
        }
        const CutsceneRules rules = FindCutsceneRules(editor);
        enum class Group { ThisStage, Automatic, Title, Other };
        const auto groupOf = [&rules](const std::string& id)
        {
            if (IsAutomaticCutscene(id)) return Group::Automatic;
            if (id == kTitleCutscene) return Group::Title;
            return rules.contains(id) ? Group::ThisStage : Group::Other;
        };
        constexpr std::array<std::pair<Group, const char*>, 4> kGroups = {{{Group::ThisStage, "This stage"},
            {Group::Automatic, "Automatic"}, {Group::Title, "Title"}, {Group::Other, "Unused"}}};
        for (const auto& [group, title] : kGroups)
        {
            if (std::none_of(names.Ids.begin(), names.Ids.end(), [&](const std::string& id) { return groupOf(id) == group; })) continue;

            ImGui::SeparatorText(title);
            if (group == Group::Other)
            {
                ImGui::SetItemTooltip("Not played by a rule in this stage.");
            }
            for (const std::string& id : names.Ids)
            {
                if (groupOf(id) != group) continue;

                const auto draft = s_Drafts.find(CutsceneLoader::Path(stage, id));
                const bool isModified = draft != s_Drafts.end() && IsDraftModified(draft->second);
                if (ImGui_NamedList::DrawRow(s_CutsceneList, listRules, id, s_SelectedCutscene, isModified))
                {
                    s_SelectedCutscene = id;
                    s_CutsceneMessage.clear();
                }
            }
        }
    }

    // 再生する場所。関卡の規則なら押すとその規則を Inspector で開く。
    void DrawCutscenePlayers(SceneEditor& editor, const std::string& id, const CutsceneRules& rules)
    {
        if (IsAutomaticCutscene(id))
        {
            ImGui_SettingsBar::Row("Played by", id == "victory" ? "This stage, on goal." : "This stage, on start.");
            return;
        }
        if (id == kTitleCutscene)
        {
            ImGui_SettingsBar::Row("Played by", "The title screen.");
            return;
        }
        const auto found = rules.find(id);
        if (found == rules.end())
        {
            ImGui_SettingsBar::Row("Played by", "No rule in this stage.");
            return;
        }
        ImGui::TextDisabled("Played by");
        for (const std::string& rule : found->second)
        {
            ImGui_SettingsBar::SameLineIfFits(rule.c_str());
            if (ImGui::SmallButton(rule.c_str()))
            {
                editor.Select(Kind::Mechanism, rule);
                ImGui_SceneEditor::FocusInspector();
            }
            ImGui::SetItemTooltip("Opens this rule in the Inspector.");
        }
    }

    void DrawCutscenePage(SceneEditor& editor, const CutsceneRules& rules, const SceneDefinitionApplier& objects)
    {
        if (s_SelectedCutscene.empty())
        {
            ImGui::TextDisabled("Select an item to edit, or choose Add.");
            if (!s_CutsceneMessage.empty()) ImGui::TextWrapped("%s", s_CutsceneMessage.c_str());
            return;
        }
        const std::string id = s_SelectedCutscene;
        const auto& stage = editor.GetDefinition();
        const std::string path = CutsceneLoader::Path(stage, id);
        CutsceneDraft& draft = GetDraft(stage, id);
        if (!draft.IsLoaded)
        {
            if (ImGui::Button("Reload"))
            {
                s_Drafts.erase(path);
            }
            if (!s_CutsceneMessage.empty()) ImGui::TextWrapped("%s", s_CutsceneMessage.c_str());
            return;
        }
        CutsceneDefinition& cutscene = draft.Definition;
        const bool isModified = IsDraftModified(draft);
        const auto scenes = SceneManager::GetInstance();
        SceneBase* scene = scenes ? scenes->GetCurrentScene() : nullptr;
        const auto cameras = CameraManager::GetInstance();
        const bool canPlay = scene && scene->CanPreviewCutscene() && !scenes->IsChangePending() && !scenes->IsLoading() &&
            cameras && !cameras->IsEditorCameraActive();
        ImGui::BeginDisabled(!canPlay);
        if (ImGui::Button("Play"))
        {
            CutsceneDefinition preview = cutscene;
            const bool isVictory = CutsceneLoader::IsVictory(stage, preview);
            if (CutsceneLoader::ValidateDraft(preview, stage, s_CutsceneMessage) &&
                CutsceneLoader::Prepare(preview, stage, isVictory, s_CutsceneMessage))
            {
                // タイトルはループごとに座標を解決するので、元の配置を渡す。
                const bool isTitle = scene->GetName() == SceneName::Title && id == kTitleCutscene;
                if (!scene->PreviewCutscene(isTitle ? cutscene : preview))
                {
                    s_CutsceneMessage = "Preview could not start.";
                }
            }
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Turn F1 off. Game stage previews restart the stage before and after playback.");
        ImGui_SettingsBar::SameLineIfFits("Save cutscene");
        if (ImGui::Button("Save cutscene"))
        {
            SaveDraft(editor, cutscene, s_CutsceneMessage);
            return;
        }
        ImGui_SettingsBar::SameLineIfFits("Copy from stage");
        ImGui::BeginDisabled(isModified);
        if (ImGui::Button("Copy from stage"))
        {
            ImGui::OpenPopup("Copy saved cutscene");
        }
        ImGui::SetItemTooltip("Replace this draft with a saved cutscene. Save or reset pending changes first.");
        if (ImGui::BeginPopup("Copy saved cutscene"))
        {
            ImGui::Text("Copy into %s. Check object IDs before saving.", id.c_str());
            std::string error;
            for (const auto& source : SceneDefinitionLoader::ListStages(error))
            {
                if (source == stage.StagePath || !ImGui::BeginMenu(source.c_str())) continue;
                SceneDefinition other;
                other.StagePath = source;
                for (const auto& clip : ImGui_StageMechanisms::ListCutscenes(other))
                {
                    if (!ImGui::MenuItem(clip.c_str())) continue;
                    CutsceneDefinition copy;
                    if (SceneDefinitionLoader::Load(source, other, s_CutsceneMessage) &&
                        CutsceneLoader::Load(other, clip, copy, s_CutsceneMessage))
                    {
                        CollectCopyTargets(draft, other, copy);
                        copy.Id = id;
                        cutscene = std::move(copy);
                        s_CutsceneMessage = "Copied to draft only. Verify actor, door and marker IDs in this stage.";
                    }
                }
                ImGui::EndMenu();
            }
            if (!error.empty())
            {
                ImGui::TextWrapped("%s", error.c_str());
            }
            ImGui::EndPopup();
        }
        ImGui::EndDisabled();
        ImGui_SettingsBar::SameLineIfFits("Revert");
        ImGui::BeginDisabled(!isModified);
        if (ImGui::Button("Revert"))
        {
            s_Drafts.erase(path);
            s_CutsceneMessage.clear();
            ImGui::EndDisabled();
            return;
        }
        ImGui::EndDisabled();
        if (isModified)
        {
            ImGui_SettingsBar::SameLineIfFits("* Unsaved");
            ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "* Unsaved");
        }
        ImGui_SettingsBar::Row("Saved to", path.c_str());
        ImGui_SettingsBar::Row("Affects", "This stage only.");
        DrawCutscenePlayers(editor, id, rules);
        ImGui_SettingsBar::Row("Takes effect", "The next time it plays. Play previews the draft. Save cutscene writes the file.");
        if (!s_CutsceneMessage.empty()) ImGui::TextWrapped("%s", s_CutsceneMessage.c_str());

        if (draft.HasWorldCoordinates)
        {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui_SettingsBar::kWarningColor);
            ImGui::TextWrapped("Copied world coordinates stay at their original positions. Check cameras, characters, effects and landing positions.");
            ImGui::PopStyleColor();
        }
        if (!draft.SourceTargets.empty() && ImGui::CollapsingHeader("Check copied IDs", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::TextWrapped("Original references from %s. Check the same IDs here before saving.", draft.CopySource.c_str());
            if (ImGui::BeginTable("Copied targets", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV))
            {
                ImGui::TableSetupColumn("Source");
                ImGui::TableSetupColumn("This stage");
                ImGui::TableHeadersRow();
                for (const auto& [key, original] : draft.SourceTargets)
                {
                    ImGui::TableNextColumn();
                    ImGui::TextWrapped("%s", original.c_str());
                    ImGui::TableNextColumn();
                    const auto local = TargetLabel(stage, key);
                    if (local != original)
                    {
                        ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "%s", local.c_str());
                    }
                    else
                    {
                        ImGui::TextWrapped("%s", local.c_str());
                    }
                }
                ImGui::EndTable();
            }
        }
        ImGui::SeparatorText("General");
        ImGui::Checkbox("Skippable", &cutscene.IsSkippable);
        ImGui::DragFloat("Total seconds", &cutscene.DurationSeconds, 0.01f, 0.1f, 600.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Timeline duration. Actual length depends on landing time.");
        EditName("Music", cutscene.Music);
        ImGui::SetItemTooltip("BGM name in sounds.json. When set, the timeline follows the music position. Empty uses real time.");
        bool hasWait = cutscene.WaitForLanding.has_value();
        if (ImGui::Checkbox("Wait for landing", &hasWait))
        {
            if (hasWait)
            {
                cutscene.WaitForLanding.emplace();
            }
            else
            {
                cutscene.WaitForLanding.reset();
            }
        }
        if (cutscene.WaitForLanding && ImGui::TreeNode("Landing settings"))
        {
            auto& wait = *cutscene.WaitForLanding;
            SelectCharacter(stage, wait.EnemyId, true, true);
            ImGui::DragFloat("Wait from", &wait.Start, 0.01f);
            ImGui::DragFloat("Resume at", &wait.Resume, 0.01f);
            ImGui::DragFloat("Timeout seconds", &wait.TimeoutSeconds, 0.05f);
            ImGui::TextWrapped("No cues inside the wait. Timeout uses the actor's Final Pose unless overridden.");
            bool hasFallback = wait.Fallback.has_value();
            if (ImGui::Checkbox("Separate landing position", &hasFallback))
            {
                if (hasFallback)
                {
                    wait.Fallback.emplace();
                }
                else
                {
                    wait.Fallback.reset();
                }
            }
            if (wait.Fallback)
            {
                DrawPose(stage, *wait.Fallback);
            }
            ImGui::TreePop();
        }
        if (!ImGui::BeginTabBar("Timeline")) return;
        const auto tab = [](const char* name, std::size_t count, auto draw)
        {
            const std::string label = std::string(name) + " (" + std::to_string(count) + ")###" + name;
            if (!ImGui::BeginTabItem(label.c_str())) return;
            if (ImGui::BeginChild("Rows", ImVec2(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
            {
                ImGui_SettingsBar::PushFieldWidth();
                draw();
                ImGui::PopItemWidth();
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        };
        tab("Camera", cutscene.Shots.size(), [&] { DrawShots(cutscene, stage, objects); });
        tab("Screen fade", cutscene.Fades.size(), [&] { DrawFades(cutscene); });
        tab("Events", cutscene.Events.size(), [&] { DrawEvents(editor, cutscene, objects); });
        tab("Final Pose", cutscene.FinalPoses.size(), [&]
        {
            ImGui::TextWrapped("Applied on completion and skip. Leave empty to keep the current position.");
            for (std::size_t index = 0; index < cutscene.FinalPoses.size(); ++index)
            {
                auto& pose = cutscene.FinalPoses[index];
                ImGui::PushID(static_cast<int>(index));
                SelectCharacter(stage, pose.EnemyId, true);
                DrawPose(stage, pose.Transform);
                const bool isRemoved = ImGui::SmallButton("Remove pose");
                ImGui::PopID();
                ImGui::Separator();
                if (isRemoved)
                {
                    cutscene.FinalPoses.erase(cutscene.FinalPoses.begin() + index);
                    break;
                }
            }
            if (ImGui::Button("Add character"))
            {
                auto& pose = cutscene.FinalPoses.emplace_back();
                if (const auto player = objects.GetPlayer())
                {
                    pose.Transform.Position = player->GetWorldPosition();
                    pose.Transform.YawDegrees = DirectX::XMConvertToDegrees(player->GetWorldRotation().y);
                }
            }
        });
        ImGui::EndTabBar();
    }
}

// ===== 規則の頁 =====

void ImGui_StageMechanisms::AddRule(SceneEditor& editor)
{
    SceneDefinition next = editor.GetDefinition();
    const std::string door = FirstDoor(next);
    const std::vector<std::string> cutscenes = ListCutscenes(next);
    if (door.empty() && cutscenes.empty())
    {
        editor.SetMessage("Place a door, or make a cutscene in the Cutscene Editor first.");
        return;
    }
    StageMechanismDefinition rule;
    rule.Id = MakeId("mechanism_", [&next](const std::string& id) { return FindById(next.Mechanisms, id) != nullptr; });
    rule.EnemyCount = 1;
    if (door.empty())
    {
        rule.ActionType = StageMechanismDefinition::Action::PlayCutscene;
        rule.TargetId = "stage_intro";
    }
    else
    {
        rule.TargetId = door;
    }
    next.Mechanisms.push_back(rule);
    if (Apply(editor, next)) editor.Select(Kind::Mechanism, rule.Id);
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
        if (ImGui_SceneEditor::BeginSearchCombo("Checkpoint", ObjectLabel(next, rule->CheckpointId).c_str()))
        {
            for (const SceneObjectDefinition& object : next.Objects)
            {
                if (IsActiveCheckpoint(object) && ImGui_SceneEditor::SearchItem(object.Label().c_str(), object.Id == rule->CheckpointId))
                {
                    rule->CheckpointId = object.Id;
                    isChanged = true;
                }
            }
            ImGui_SceneEditor::EndSearchCombo();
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
        if (rule->ActionType == Action::PlayCutscene)
        {
            rule->TargetId = "stage_intro";
        }
        if (rule->ActionType == Action::Victory) rule->TargetId = StageMechanismController::kGoalVictoryCutscene;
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
    else if (rule->ActionType == Action::OpenDoor)
    {
        isChanged |= SelectTarget("Target", next, true, rule->TargetId);
    }
    else
    {
        isChanged |= SelectTarget("Cutscene", next, false, rule->TargetId);
        if (ImGui::Button("Edit cutscene"))
        {
            OpenCutscene(rule->TargetId);
        }
        ImGui_SettingsBar::SameLineIfFits("New cutscene");
        if (ImGui::Button("New cutscene"))
        {
            const std::string created = ImGui_NamedList::UniqueName(GetCutsceneNames(next), kNewCutsceneName);
            std::string error;
            if (CreateCutscene(next, created, error))
            {
                rule->TargetId = created;
                isChanged = true;
                OpenCutscene(created);
            }
            else editor.SetMessage(error);
        }
    }
    if (isChanged)
    {
        Apply(editor, next);
        return;
    }
    std::erase_if(next.Mechanisms, [&id](const StageMechanismDefinition& item) { return item.Id == id; });
    DeleteButton(editor, next);
}

// ===== 演出の編集窓 =====

std::vector<std::string> ImGui_StageMechanisms::ListCutscenes(const SceneDefinition& stage)
{
    std::vector<std::string> ids;
    if (stage.StagePath.empty()) return ids;
    std::error_code error;
    const auto root = AssetPath::ResolveFilePath(stage.StagePath).parent_path();
    for (std::filesystem::directory_iterator it(root, error), end; !error && it != end; it.increment(error))
    {
        if (!it->is_regular_file(error) || it->path().extension() != L".json") continue;
        const auto stem = it->path().stem().u8string();
        if (stem.starts_with(u8"cutscene_") && stem.size() > 9)
        {
            ids.emplace_back(stem.begin() + 9, stem.end());
        }
    }
    if (error)
    {
        s_CutsceneMessage = error.message();
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

void ImGui_StageMechanisms::OpenCutscene(const std::string& id)
{
    ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Cutscenes) = true;
    s_IsCutsceneFocusRequested = true;
    if (!id.empty() && id != s_SelectedCutscene)
    {
        s_SelectedCutscene = id;
        s_CutsceneMessage.clear();
    }
}

void ImGui_StageMechanisms::DrawMarkers(SceneEditor& editor)
{
    const auto& stage = editor.GetDefinition();
    if (ImGui::Button("Add marker at camera target"))
    {
        SceneDefinition next = stage;
        const std::string id = std::to_string(next.NextObjectId++);
        auto& marker = next.Markers[id];
        marker.Name = "Marker " + id;
        Vector3 cameraPosition;
        GetCurrentView(cameraPosition, marker.Position);
        Apply(editor, next);
    }
    for (const auto& [id, marker] : stage.Markers)
    {
        ImGui::PushID(id.c_str());
        auto edited = marker;
        ImGui::Text("#%s", id.c_str());
        bool isChanged = EditName("Name", edited.Name);
        isChanged |= ImGui::DragFloat3("Position", &edited.Position.x, 0.05f);
        isChanged |= ImGui::DragFloat("Yaw", &edited.YawDegrees, 0.5f);
        const bool isRemoved = ImGui::SmallButton("Remove marker");
        ImGui::PopID();
        if (!isChanged && !isRemoved) continue;
        SceneDefinition next = stage;
        if (isRemoved)
        {
            next.Markers.erase(id);
        }
        else
        {
            next.Markers.at(id) = edited;
        }
        Apply(editor, next);
        break;
    }
}

void ImGui_StageMechanisms::DrawCutsceneEditor(SceneEditor& editor, const SceneDefinitionApplier& objects)
{
    // この窓を閉じていても、演出の失敗は Inspector で知らせる。
    if (SceneBase* scene = SceneManager::GetInstance()->GetCurrentScene())
    {
        if (const std::string error = scene->TakePreviewError(); !error.empty())
        {
            s_CutsceneMessage = error;
            editor.SetMessage("Cutscene problem: " + error);
        }
    }
    bool& isOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Cutscenes);
    if (!isOpen) return;

    if (std::exchange(s_IsCutsceneFocusRequested, false)) ImGui::SetNextWindowFocus();
    // 保存済みの配置にこの窓がまだないときは、Inspector と同じ場所の分頁にする。
    if (const ImGuiWindow* inspector = ImGui::FindWindowByName(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Inspector));
        inspector && inspector->DockId != 0)
    {
        ImGui::SetNextWindowDockID(inspector->DockId, ImGuiCond_FirstUseEver);
    }
    if (!ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Cutscenes), &isOpen, ImGuiWindowFlags_HorizontalScrollbar))
    {
        ImGui::End();
        return;
    }
    if (editor.GetDefinition().StagePath.empty())
    {
        ImGui::TextWrapped("Save the stage in its own folder before editing cutscenes.");
        ImGui::End();
        return;
    }
    if (s_SelectedStage != editor.GetDefinition().StagePath)
    {
        s_SelectedStage = editor.GetDefinition().StagePath;
        s_CutsceneMessage.clear();
        const auto ids = ListCutscenes(editor.GetDefinition());
        if (std::ranges::find(ids, s_SelectedCutscene) == ids.end())
        {
            s_SelectedCutscene.clear();
        }
    }
    if (ImGui::CollapsingHeader("Stage markers"))
    {
        DrawMarkers(editor);
    }
    const bool isStacked = ImGui::GetContentRegionAvail().x < 540.0f;
    const float listHeight = std::clamp(ImGui::GetContentRegionAvail().y * 0.36f, 80.0f, 180.0f);
    if (!isStacked)
    {
        ImGui::SetNextWindowSizeConstraints(ImVec2(150.0f, 0.0f), ImVec2(ImGui::GetContentRegionAvail().x - 280.0f, FLT_MAX));
    }
    const bool isListVisible = isStacked
        ? ImGui::BeginChild("CutscenesCompact", ImVec2(0.0f, listHeight), ImGuiChildFlags_Border, ImGuiWindowFlags_HorizontalScrollbar)
        : ImGui::BeginChild("Cutscenes", ImVec2(190.0f, 0.0f), ImGuiChildFlags_Border | ImGuiChildFlags_ResizeX, ImGuiWindowFlags_HorizontalScrollbar);
    if (isListVisible)
    {
        DrawCutsceneList(editor);
    }
    ImGui::EndChild();
    if (!isStacked)
    {
        ImGui::SameLine();
    }
    if (ImGui::BeginChild("Cutscene", ImVec2(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
    {
        ImGui_SettingsBar::PushFieldWidth();
        DrawCutscenePage(editor, FindCutsceneRules(editor), objects);
        ImGui::PopItemWidth();
    }
    ImGui::EndChild();
    ImGui::End();
}

// ===== 扉の項目（Object 頁から） =====

void ImGui_StageMechanisms::VisitEffectNames(const std::function<void(std::string& effectName)>& visit)
{
    for (auto& [path, draft] : s_Drafts)
    {
        draft.Saved.VisitEffectNames(visit);
        draft.Definition.VisitEffectNames(visit);
    }
}

bool ImGui_StageMechanisms::DrawDoor(SceneObjectDefinition& object, SceneEditor& editor)
{
    StageDoorDefinition* door = &*object.Door;
    ImGui::SeparatorText("Opening");
    bool isChanged = ImGui::Checkbox("Starts open", &door->StartsOpen);
    ImGui::SetItemTooltip("Open when the stage starts. Close it with a cutscene's Close door event.");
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
