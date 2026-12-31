#include "Tools/Editor/Scene/ImGui_SceneEditor.h"
#include "Scene/Definition/SceneDefinitionLoader.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include "Core/Game.h"
#include "Scene/LightingBlender.h"
#include "Scene/Stage/StageEnvironment.h"
#include "Object/Character/EnemyManager.h"

#include "Graphics/Device/Renderer.h"

#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/Terrain/StageBuilding.h"

#include "File/AssetPath.h"
#include "Resource/ResourceManager.h"

#include "Tools/Editor/Character/ImGui_LucianAnimationEditor.h"
#include "Tools/Editor/ImGui_GameSettings.h"
#include "Tools/Editor/Rendering/ImGui_ParticleEffects.h"
#include "Tools/Editor/Rendering/ImGui_ModelAppearance.h"
#include "Tools/Editor/Scene/ImGui_AreaSettings.h"
#include "Tools/Editor/Scene/ImGui_StageMechanisms.h"
#include "Tools/Editor/Scene/ImGui_Transform.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_ConfirmDialog.h"
#include "Tools/ImGui_NamedList.h"
#include "Tools/ImGui_SettingsBar.h"
#include "Tools/ImGui_ToolLayout.h"
#include "Tools/ImGui_Tooltip.h"

using namespace DirectX::SimpleMath;

// ===== 細部（Draw が呼ぶ各頁。無名名前空間は使う前に置く） =====

namespace
{
    // ----- 共通の部品 -----
    using Kind = EditorSelection::Kind;

    bool EditText(const char* label, std::string& value)
    {
        std::array<char, 2048> buffer{};
        std::snprintf(buffer.data(), buffer.size(), "%s", value.c_str());
        if (!ImGui::InputText(label, buffer.data(), buffer.size())) return false;

        value = buffer.data();
        return true;
    }

    template<typename T>
    bool SelectProfile(const char* label, const std::map<std::string, T>& profiles,
        std::string& selected, bool canUseDefault)
    {
        bool isChanged = false;
        const char* preview = (selected.empty()) ? "Scene default" : selected.c_str();
        if (ImGui_SceneEditor::BeginSearchCombo(label, preview))
        {
            if (canUseDefault && ImGui_SceneEditor::SearchItem("Scene default", selected.empty()))
            {
                selected.clear();
                isChanged = true;
            }
            for (const auto& [id, settings] : profiles)
            {
                (void)settings;
                if (ImGui_SceneEditor::SearchItem(id.c_str(), selected == id))
                {
                    selected = id;
                    isChanged = true;
                }
            }
            ImGui_SceneEditor::EndSearchCombo();
        }
        return isChanged;
    }

    bool DrawMovement(AreaMovementSettings& settings, bool hasRailPath = false)
    {
        int mode = static_cast<int>(settings.Mode);
        bool isChanged = ImGui::Combo("Movement mode", &mode, "Free3D\0SideAxis\0TopDown2D\0Rail\0");
        ImGui::SetItemTooltip(
            "移動方式。\n"
            "Free3D: カメラ基準で自由に 3D 移動。\n"
            "SideAxis: Move axis に沿った横スクロール移動。\n"
            "TopDown2D: 見下ろし視点の 2D 移動。\n"
            "Rail: Rail point / Rail axis の線上に沿って移動。");
        if (isChanged)
        {
            settings.Mode = static_cast<AreaMovementMode>(mode);
        }
        if (settings.Mode == AreaMovementMode::SideAxis)
        {
            isChanged |= ImGui::DragFloat3("Move axis (XZ)", &settings.MoveAxis.x, 0.01f);
            ImGui::SetItemTooltip("SideAxis で左右に移動する水平方向。Y は使わない。");
            isChanged |= ImGui::Checkbox("Use horizontal input along axis", &settings.IsSideAxisHorizontalInputEnabled);
            ImGui::SetItemTooltip("左右入力を移動軸の正負に割り当てる。無効時は従来どおり入力方向を移動軸に投影する。");
        }
        const bool isPathRail = settings.Mode == AreaMovementMode::Rail && hasRailPath;
        if (!isPathRail)
        {
            isChanged |= ImGui::Checkbox("Align to rail while moving", &settings.IsRailAlignmentEnabled);
            ImGui::SetItemTooltip("移動中、キャラクターをレールの線へ少しずつ寄せる。");
        }
        if (!isPathRail && (settings.Mode == AreaMovementMode::Rail || settings.IsRailAlignmentEnabled))
        {
            isChanged |= ImGui::DragFloat3("Rail point", &settings.RailPoint.x, 0.05f);
            ImGui::SetItemTooltip("レールが通る一点（ワールド座標）。");
            isChanged |= ImGui::DragFloat3("Rail axis (XZ)", &settings.RailAxis.x, 0.01f);
            ImGui::SetItemTooltip("レールの向き。水平方向だけを使う。");
            isChanged |= ImGui::DragFloat("Rail align speed", &settings.RailAlignSpeed, 0.1f, 0.0f, 1000.0f);
            ImGui::SetItemTooltip("レールへ寄せる速さ。大きいほど早く線上へ戻る。");
        }
        isChanged |= ImGui::DragFloat("Direction hold (sec)", &settings.DirectionHoldSeconds, 0.05f, 0.0f, 60.0f);
        ImGui::SetItemTooltip(
            "移動方式が切り替わった直後、切り替え前の進行方向をこの秒数だけ保つ。\n"
            "カメラが急に変わっても、同じ入力のまま走り続けられる。0 で無効。");
        isChanged |= ImGui::DragFloat("Hold break angle (deg)", &settings.DirectionHoldBreakAngleDegrees, 0.5f, 0.0f, 180.0f);
        ImGui::SetItemTooltip("方向保持中に入力がこの角度以上変わったら、保持をやめて新しい入力に従う。");
        return isChanged;
    }
}

// Game Settings の外輪郭の頁も使うので、名前空間の外に置く。
const char* ImGui_SceneEditor::ObjectTypeName(SceneObjectType type)
{
    switch (type)
    {
    case SceneObjectType::StageGround: return "Ground";
    case SceneObjectType::StagePlatform: return "Platform";
    case SceneObjectType::StageDoor: return "Door";
    case SceneObjectType::StageRamp: return "Ramp";
    case SceneObjectType::StageCylinder: return "Cylinder";
    case SceneObjectType::Lucian: return "Player";
    case SceneObjectType::EnemyRobot: return "Enemy Robot (Melee)";
    case SceneObjectType::EnemyRobotRanged: return "Enemy Robot (Ranged)";
    case SceneObjectType::EnemyRobotFlying: return "Enemy Robot (Flying)";
    case SceneObjectType::EnemyRobotBoss: return "Enemy Robot (Boss)";
    case SceneObjectType::Goal: return "Goal";
    case SceneObjectType::Checkpoint: return "Checkpoint";
    case SceneObjectType::StageBuilding: return "Building";
    }
    return "Unknown";
}

namespace
{
    using ImGui_SceneEditor::ObjectTypeName;

    // ----- 左の一覧（Scene Contents） -----
    enum class FileAction { None, New, Load, SaveAs, RestoreUntitled };
    struct FileControls
    {
        std::string Path = "assets/stage/new_stage/new_stage.json";
        std::string Source;
        std::string PendingPath;
        FileAction Pending = FileAction::None;
    };
    FileControls s_Files;
    ImGuiTextFilter s_Filter;
    bool s_HasMatch = true;

    void ExecuteFileAction(SceneEditor& editor)
    {
        std::string message;
        const FileAction action = s_Files.Pending;
        s_Files.Pending = FileAction::None;
        if (action == FileAction::New)
        {
            if (!editor.NewStage(message))
            {
                editor.SetStageFileMessage(message);
                return;
            }
            editor.SetStageFileMessage("Created a new stage draft; rebuilding the world.");
            s_Files.Path = "assets/stage/new_stage/new_stage.json";
        }
        if (action == FileAction::Load)
        {
            if (editor.Load(s_Files.PendingPath, message))
            {
                message = editor.IsModified() ? "Restored the unsaved stage draft." : "Loaded stage; rebuilding the world.";
            }
            editor.SetStageFileMessage(message);
        }
        if (action == FileAction::RestoreUntitled)
        {
            editor.RestoreUntitledDraft();
            s_Files.Path = "assets/stage/new_stage/new_stage.json";
            editor.SetStageFileMessage("Restored the unsaved new stage.");
        }
        if (action == FileAction::SaveAs)
        {
            editor.RequestSave(s_Files.PendingPath);
        }
    }

    void RequestFileAction(SceneEditor& editor, FileAction action)
    {
        s_Files.Pending = action;
        s_Files.PendingPath = s_Files.Path;
        const bool isConfirm = editor.IsModified() && (action == FileAction::New || action == FileAction::Load || action == FileAction::RestoreUntitled);
        if (isConfirm)
        {
            ImGui::OpenPopup("Discard stage changes?");
        }
        else
        {
            ExecuteFileAction(editor);
        }
    }

    // 新規作成、読み込み、保存の操作と確認ダイアログを描く。
    void DrawFiles(SceneEditor& editor)
    {
        if (s_Files.Source != editor.GetSourcePath())
        {
            s_Files.Source = editor.GetSourcePath();
            if (!s_Files.Source.empty())
            {
                s_Files.Path = s_Files.Source;
            }
        }
        const std::string& sourcePath = editor.GetSourcePath();
        std::string currentFile = "No stage open";
        if (!sourcePath.empty())
        {
            const std::size_t separator = sourcePath.find_last_of("/\\");
            currentFile = (separator == std::string::npos) ? sourcePath : sourcePath.substr(separator + 1);
        }
        else if (editor.HasDefinition())
        {
            currentFile = "Untitled stage";
        }
        if (editor.IsModified())
        {
            currentFile += " *";
        }
        ImGui::TextUnformatted(currentFile.c_str());
        if (!sourcePath.empty())
        {
            ImGui_Tooltip::Show(sourcePath.c_str());
        }

        EditText("JSON path", s_Files.Path);
        ImGui_Tooltip::Show("開くファイル、または別名で保存するファイルのパスを指定します。上には編集中のステージの名前を表示します。");
        if (ImGui_SceneEditor::BeginSearchCombo("Stage files", "assets/stage/"))
        {
            std::string message;
            for (const auto& path : SceneDefinitionLoader::ListStages(message))
            {
                if (ImGui_SceneEditor::SearchItem(path.c_str())) s_Files.Path = path;
            }
            if (!message.empty()) ImGui::TextWrapped("%s", message.c_str());
            ImGui_SceneEditor::EndSearchCombo();
        }
        if (ImGui::Button("New stage"))
        {
            RequestFileAction(editor, FileAction::New);
        }
        ImGui_SettingsBar::SameLineIfFits("Open");
        if (ImGui::Button("Open"))
        {
            RequestFileAction(editor, FileAction::Load);
        }
        if (editor.HasUntitledDraft() && ImGui::Button("Restore unsaved new stage"))
        {
            RequestFileAction(editor, FileAction::RestoreUntitled);
        }
        ImGui::BeginDisabled(!editor.HasDefinition());
        if (ImGui::Button("Save stage"))
        {
            if (editor.GetSourcePath().empty() || s_Files.Path != editor.GetSourcePath())
            {
                RequestFileAction(editor, FileAction::SaveAs);
            }
            else
            {
                editor.RequestSave(editor.GetSourcePath());
            }
        }
        ImGui_Tooltip::Show("このステージの物件配置、エリア、カメラと照明の設定を保存します。共通設定は各ページで保存します。");
        ImGui_SettingsBar::SameLineIfFits("Save as");
        if (ImGui::Button("Save as"))
        {
            RequestFileAction(editor, FileAction::SaveAs);
        }
        ImGui_Tooltip::Show("空のフォルダーへステージと保存済みの演出をコピーします。演出の下書きは元のステージに残ります。");
        ImGui::EndDisabled();
        if (ImGui_ConfirmDialog::Begin("Discard stage changes?"))
        {
            ImGui::TextUnformatted("Discard unsaved stage changes?");
            const ImGui_ConfirmDialog::Result result = ImGui_ConfirmDialog::DrawButtons("Discard");
            if (result == ImGui_ConfirmDialog::Result::Confirmed)
            {
                ExecuteFileAction(editor);
                ImGui::CloseCurrentPopup();
            }
            if (result == ImGui_ConfirmDialog::Result::Cancelled)
            {
                s_Files.Pending = FileAction::None;
            }
            ImGui::EndPopup();
        }
        if (!editor.GetStageFileMessage().empty())
        {
            ImGui::TextWrapped("%s", editor.GetStageFileMessage().c_str());
        }
    }

    void RevealDuringSearch(const char* label)
    {
        if (!s_Filter.IsActive()) return;

        // 検索中の展開で、ふだんの開閉状態を書き換えない。
        ImGui::PushID("Search expansion");
        ImGui::SetNextItemStorageID(ImGui::GetID(label));
        ImGui::PopID();
        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    }

    // 一覧の項目を二度押したとき、Inspector を開いて前に出す要求。Inspector を描く前に受け取る。
    bool s_IsInspectorFocusRequested = false;

    void RequestInspectorOnDoubleClick()
    {
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
        {
            s_IsInspectorFocusRequested = true;
        }
    }

    // keywords は検索だけに使う語。頁の中の項目名でも、その頁を探せるようにする。
    void Item(SceneEditor& editor, Kind kind, const std::string& id, const std::string& label, const char* keywords = "", bool isModified = false)
    {
        if (!s_Filter.PassFilter(label.c_str()) && !s_Filter.PassFilter(keywords)) return;
        s_HasMatch = true;

        const EditorSelection& selected = editor.GetSelection();
        ImGui::PushID(static_cast<int>(kind));
        // 未保存の印で ID が変わらないよう、### 以降を ID にする。
        const std::string text = label + ((isModified) ? " *" : "") + "###" + label;
        if (ImGui::Selectable(text.c_str(), selected.Type == kind && selected.Id == id))
        {
            editor.Select(kind, id);
        }
        RequestInspectorOnDoubleClick();
        ImGui::PopID();
    }

    std::string FolderPath(const SceneDefinition& definition, std::uint64_t id)
    {
        if (!id) return "Unfiled";
        std::string path;
        while (id)
        {
            const auto& folder = definition.Folders.at(id);
            path = folder.Name + (path.empty() ? "" : " / " + path);
            id = folder.ParentId;
        }
        return path;
    }

    void MoveMenu(SceneEditor& editor, const std::vector<std::string>& ids)
    {
        if (!ImGui::BeginMenu("Move to folder")) return;
        if (ImGui::MenuItem("Unfiled"))
        {
            editor.MoveObjects(ids, 0);
        }
        for (const auto& [id, folder] : editor.GetDefinition().Folders)
        {
            const std::string label = FolderPath(editor.GetDefinition(), id) + "  #" + std::to_string(id);
            if (ImGui::MenuItem(label.c_str()))
            {
                editor.MoveObjects(ids, id);
            }
        }
        ImGui::EndMenu();
    }

    bool IsLocating(const SceneEditor& editor)
    {
        return editor.HasSelectionChanged() && editor.GetSelection().Type == Kind::Object;
    }

    void DrawObjectGroups(SceneEditor& editor, const SceneDefinition& definition)
    {
        enum class View { Hierarchy, Type, Folder };
        static View s_View = View::Hierarchy;
        std::vector<std::string> selectedIds = editor.GetSelectedObjectIds();
        static std::string s_Anchor;
        const EditorSelection& current = editor.GetSelection();
        bool isLocating = IsLocating(editor);
        if (editor.HasSelectionChanged())
        {
            s_Anchor.clear();
            if (isLocating)
            {
                s_Anchor = current.Id;
            }
            editor.AcknowledgeSelection();
        }
        const auto mode = [&](const char* label, View view)
        {
            if (ImGui::RadioButton(label, s_View == view))
            {
                s_View = view;
                isLocating = current.Type == Kind::Object;
                s_Anchor = current.Id;
            }
        };
        mode("Hierarchy", View::Hierarchy);
        ImGui_SettingsBar::SameLineIfFits("By type    ");
        mode("By type", View::Type);
        ImGui_SettingsBar::SameLineIfFits("By folder    ");
        mode("By folder", View::Folder);
        const bool isExpanding = ImGui::SmallButton("Expand all");
        ImGui_SettingsBar::SameLineIfFits("Collapse all");
        const bool isCollapsing = ImGui::SmallButton("Collapse all");
        static std::string s_NewFolder;
        if (s_View == View::Folder)
        {
            EditText("Folder name", s_NewFolder);
            ImGui::BeginDisabled(s_NewFolder.empty());
            if (ImGui::Button("New folder"))
            {
                editor.AddFolder(0, s_NewFolder);
                s_NewFolder.clear();
            }
            ImGui::EndDisabled();
        }
        if (selectedIds.size() > 1)
        {
            ImGui::Text("%zu selected", selectedIds.size());
        }
        ImGui::TextWrapped("Ctrl / Shift select  |  Right-click to manage");
        const bool isSearching = s_Filter.IsActive();
        std::vector<std::string> visible;
        std::string clicked;
        bool isSnapRequested = false;
        bool isDuplicating = false;
        std::uint64_t removeFolder = 0;
        const SceneObjectDefinition* target = isLocating ? definition.FindObject(current.Id) : nullptr;
        std::optional<std::string> newParent;
        std::optional<std::uint64_t> newFolder;
        const auto acceptDrop = []()
        {
            if (!ImGui::BeginDragDropTarget()) return false;
            const bool isDelivered = ImGui::AcceptDragDropPayload("STAGE_OBJECTS") != nullptr;
            ImGui::EndDragDropTarget();
            return isDelivered;
        };
        if (s_View == View::Hierarchy)
        {
            ImGui::Button("World (drop to unparent)", ImVec2(-1, 0));
            if (acceptDrop())
            {
                newParent = "";
            }
        }
        const auto row = [&](const SceneObjectDefinition& object)
        {
            visible.push_back(object.Id);
            const bool isSelected = std::ranges::find(selectedIds, object.Id) != selectedIds.end();
            std::string label = object.Label();
            if (s_View != View::Type || isSearching)
            {
                label += " (" + std::string(ObjectTypeName(object.Type)) + ")";
            }
            if (!object.IsActive)
            {
                label += " [inactive]";
            }
            if (object.IsSummoned)
            {
                label += " [summon]";
            }
            ImGui::PushID(object.Id.c_str());
            if (ImGui::Selectable((label + "###row").c_str(), isSelected))
            {
                clicked = object.Id;
            }
            RequestInspectorOnDoubleClick();
            if (s_View != View::Type && ImGui::BeginDragDropSource())
            {
                if (!isSelected)
                {
                    selectedIds = {object.Id};
                    s_Anchor = object.Id;
                    editor.Select(Kind::Object, object.Id);
                    editor.AcknowledgeSelection();
                }
                ImGui::SetDragDropPayload("STAGE_OBJECTS", nullptr, 0);
                ImGui::Text("%zu selected", selectedIds.size());
                ImGui::EndDragDropSource();
            }
            if (s_View == View::Hierarchy && acceptDrop())
            {
                newParent = object.Id;
            }
            if (&object == target)
            {
                ImGui::SetScrollHereY();
            }
            ImGui::SetItemTooltip("%s\n%s", label.c_str(), FolderPath(definition, object.FolderId).c_str());
            if (ImGui::BeginPopupContextItem("Manage object"))
            {
                if (!isSelected)
                {
                    selectedIds = {object.Id};
                    s_Anchor = object.Id;
                    editor.Select(Kind::Object, object.Id);
                    editor.AcknowledgeSelection();
                }
                std::string name = object.Name;
                if (EditText("Name", name))
                {
                    editor.RenameObject(object.Id, name);
                }
                MoveMenu(editor, selectedIds);
                ImGui::Separator();
                ScenePlacementTool& placement = editor.GetPlacementTool();
                const bool isEnabled = editor.IsEnabled();
                if (ImGui::MenuItem("Move with Mouse", nullptr, false, isEnabled))
                {
                    placement.BeginSelectionMove(editor);
                }
                if (ImGui::MenuItem("Snap to Grid", nullptr, false, isEnabled && placement.CanSnapToGrid()))
                {
                    isSnapRequested = true;
                }
                ImGui::SetItemTooltip("Uses Snap XZ and Snap Y in Editor Tools (F1).");
                ImGui::Separator();
                if (ImGui::MenuItem("Duplicate selection"))
                {
                    isDuplicating = true;
                }
                if (selectedIds.size() == 1 && object.Type != SceneObjectType::Lucian)
                {
                    if (ImGui::MenuItem("Place Copies", nullptr, false, isEnabled))
                    {
                        placement.BeginCopyPlacement(editor, object);
                    }
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        };
        const auto group = [&](const std::string& key, const std::string& name, std::size_t count, bool hasTarget)
        {
            if (isExpanding || isCollapsing || hasTarget)
            {
                ImGui::SetNextItemOpen(!isCollapsing);
            }
            return ImGui::TreeNodeEx(key.c_str(), ImGuiTreeNodeFlags_SpanAvailWidth, "%s (%zu)", name.c_str(), count);
        };
        if (isSearching)
        {
            for (const auto& object : definition.Objects)
            {
                const std::string text = object.Label() + " " + ObjectTypeName(object.Type) + " " + FolderPath(definition, object.FolderId);
                if (!s_Filter.PassFilter(text.c_str())) continue;
                s_HasMatch = true;
                row(object);
            }
        }
        else if (s_View == View::Hierarchy)
        {
            std::map<std::string, std::vector<const SceneObjectDefinition*>> children;
            for (const auto& object : definition.Objects)
            {
                children[object.ParentId].push_back(&object);
            }
            std::vector<std::string> ancestors;
            for (const auto* item = target; item && !item->ParentId.empty(); item = definition.FindObject(item->ParentId))
            {
                ancestors.push_back(item->ParentId);
            }
            const auto drawChildren = [&](const auto& self, const std::string& parentId) -> void
            {
                const auto branch = children.find(parentId);
                if (branch == children.end()) return;
                for (const auto* object : branch->second)
                {
                    if (!children.contains(object->Id))
                    {
                        ImGui::Indent();
                        row(*object);
                        ImGui::Unindent();
                        continue;
                    }
                    ImGui::PushID(object->Id.c_str());
                    const bool hasTarget = std::ranges::find(ancestors, object->Id) != ancestors.end();
                    if (isExpanding || isCollapsing || hasTarget)
                    {
                        ImGui::SetNextItemOpen(!isCollapsing);
                    }
                    const bool isOpen = ImGui::TreeNodeEx("##branch", ImGuiTreeNodeFlags_NoTreePushOnOpen |
                        ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanTextWidth);
                    ImGui::PopID();
                    ImGui::SameLine(0.0f, 0.0f);
                    row(*object);
                    if (isOpen)
                    {
                        ImGui::Indent();
                        self(self, object->Id);
                        ImGui::Unindent();
                    }
                }
            };
            drawChildren(drawChildren, "");
        }
        else if (s_View == View::Type)
        {
            for (SceneObjectType type : ImGui_SceneEditor::kObjectTypeOrder)
            {
                const auto count = std::ranges::count(definition.Objects, type, &SceneObjectDefinition::Type);
                if (!count || !group(ObjectTypeName(type), ObjectTypeName(type), count, target && target->Type == type)) continue;
                for (const auto& object : definition.Objects)
                {
                    if (object.Type == type)
                    {
                        row(object);
                    }
                }
                ImGui::TreePop();
            }
        }
        else
        {
            const auto folderNode = [&](const auto& self, std::uint64_t id) -> void
            {
                const auto count = std::ranges::count(definition.Objects, id, &SceneObjectDefinition::FolderId);

                bool hasTarget = target && target->FolderId == id;
                for (auto parent = target ? target->FolderId : 0; parent; parent = definition.Folders.at(parent).ParentId)
                {
                    if (parent == id)
                    {
                        hasTarget = true;
                    }
                }
                std::string name = id ? definition.Folders.at(id).Name : "Unfiled";
                const std::string key = "folder" + std::to_string(id);
                const bool isOpen = group(key, name, count, hasTarget);
                if (acceptDrop())
                {
                    newFolder = id;
                }
                const std::string popup = key + " options";
                if (id && ImGui::BeginPopupContextItem(popup.c_str()))
                {
                    if (EditText("Folder name", name))
                    {
                        editor.RenameFolder(id, name);
                    }
                    EditText("Child name", s_NewFolder);
                    if (!s_NewFolder.empty() && ImGui::MenuItem("New subfolder"))
                    {
                        editor.AddFolder(id, s_NewFolder);
                        s_NewFolder.clear();
                    }
                    if (ImGui::MenuItem("Remove folder only"))
                    {
                        removeFolder = id;
                    }
                    ImGui::EndPopup();
                }
                if (!isOpen) return;
                if (id)
                {
                    for (const auto& [child, folder] : definition.Folders)
                    {
                        if (folder.ParentId == id)
                        {
                            self(self, child);
                        }
                    }
                }
                for (const auto& object : definition.Objects)
                {
                    if (object.FolderId == id)
                    {
                        row(object);
                    }
                }
                ImGui::TreePop();
            };
            folderNode(folderNode, 0);
            for (const auto& [id, folder] : definition.Folders)
            {
                if (!folder.ParentId)
                {
                    folderNode(folderNode, id);
                }
            }
        }
        // 一覧を描き終えてから定義を更新する。
        if (newParent)
        {
            std::string error;
            editor.ReparentSelection(*newParent, error);
            editor.SetMessage(error);
            return;
        }
        if (newFolder)
        {
            editor.MoveObjects(selectedIds, *newFolder);
        }
        if (removeFolder)
        {
            editor.RemoveFolder(removeFolder);
        }
        if (!clicked.empty())
        {
            const auto anchor = std::ranges::find(visible, s_Anchor);
            const auto hit = std::ranges::find(visible, clicked);
            const auto selected = std::ranges::find(selectedIds, clicked);
            if (ImGui::GetIO().KeyShift && anchor != visible.end())
            {
                selectedIds.assign(std::min(anchor, hit), std::max(anchor, hit) + 1);
            }
            else
            {
                s_Anchor = clicked;
                if (!ImGui::GetIO().KeyCtrl)
                {
                    selectedIds = {clicked};
                }
                else if (selected == selectedIds.end())
                {
                    selectedIds.push_back(clicked);
                }
                else
                {
                    selectedIds.erase(selected);
                    if (!selectedIds.empty())
                    {
                        clicked = selectedIds.back();
                    }
                }
            }
            editor.SelectObjects(selectedIds, clicked);
            editor.AcknowledgeSelection();
        }
        if (isSnapRequested)
        {
            editor.GetPlacementTool().SnapSelectionToGrid(editor);
        }
        if (isDuplicating)
        {
            std::string error;
            editor.DuplicateObjects(selectedIds, error);
            editor.SetMessage(error);
        }
    }

    void DrawSceneLayout(SceneEditor& editor, const SceneDefinition& definition)
    {
        if (ImGui::TreeNodeEx("Editor Tools (F1)", ImGuiTreeNodeFlags_DefaultOpen))
        {
            if (!editor.IsEnabled())
            {
                ImGui::TextDisabled("Press F1 to enable editing tools.");
            }
            ImGui::BeginDisabled(!editor.IsEnabled());
            editor.GetPlacementTool().DrawControls(editor);
            ImGui::EndDisabled();
            ImGui::TreePop();
        }
        ImGui::Separator();
        RevealDuringSearch("Scene layout");
        if (IsLocating(editor))
        {
            ImGui::SetNextItemOpen(true);
        }
        // 見た目だけを一段下げ、移動前からある一覧の ID を保つ。
        if (!ImGui::TreeNodeEx("Scene layout", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_NoTreePushOnOpen)) return;

        ImGui::Indent();
        RevealDuringSearch("Objects");
        if (IsLocating(editor))
        {
            ImGui::SetNextItemOpen(true);
        }
        if (ImGui::TreeNodeEx("Objects", ImGuiTreeNodeFlags_DefaultOpen))
        {
            static SceneObjectType s_NewType = SceneObjectType::StageGround;
            if (ImGui_SceneEditor::BeginSearchCombo("New type", ObjectTypeName(s_NewType)))
            {
                for (SceneObjectType type : ImGui_SceneEditor::kObjectTypeOrder)
                {
                    // 主役は一人だけなので追加できない。
                    if (type == SceneObjectType::Lucian) continue;
                    if (ImGui_SceneEditor::SearchItem(ObjectTypeName(type), type == s_NewType))
                    {
                        s_NewType = type;
                    }
                }
                ImGui_SceneEditor::EndSearchCombo();
            }
            static int s_BuildingIndex = 1;
            if (s_NewType == SceneObjectType::StageBuilding) ImGui::SliderInt("Building model", &s_BuildingIndex, 1, StageBuilding::kModelCount);
            if (ImGui::Button("Add object"))
            {
                std::string error;
                editor.AddObject(s_NewType, error, s_BuildingIndex);
                editor.SetMessage(error);
            }
            ImGui_SettingsBar::SameLineIfFits("Place with mouse");
            ImGui::BeginDisabled(!editor.IsEnabled());
            if (ImGui::Button("Place with mouse"))
            {
                editor.GetPlacementTool().BeginPlacement(s_NewType, s_BuildingIndex);
            }
            ImGui::EndDisabled();
            ImGui::SetItemTooltip("F1 must be on. Grid and snap are in Editor Tools (F1).");
            ImGui::Separator();
            DrawObjectGroups(editor, definition);
            ImGui::TreePop();
        }
        RevealDuringSearch("Areas");
        if (ImGui::TreeNodeEx("Areas", ImGuiTreeNodeFlags_DefaultOpen))
        {
            if (ImGui::Button("Add area"))
            {
                editor.AddArea();
            }
            ImGui_SettingsBar::SameLineIfFits("Place with mouse");
            ImGui::BeginDisabled(!editor.IsEnabled());
            if (ImGui::Button("Place with mouse"))
            {
                editor.GetPlacementTool().BeginAreaPlacement();
            }
            ImGui::EndDisabled();
            const auto& selected = editor.GetSelection();
            const char* preview = selected.Type == Kind::Area ? selected.Id.c_str() : "Find area...";
            if (ImGui_SceneEditor::BeginSearchCombo("Area", preview))
            {
                for (const auto& area : definition.StageAreas)
                {
                    if (ImGui_SceneEditor::SearchItem(area.Id.c_str(), selected.Type == Kind::Area && area.Id == selected.Id))
                    {
                        editor.Select(Kind::Area, area.Id);
                        ImGui_SceneEditor::FocusInspector();
                    }
                }
                ImGui_SceneEditor::EndSearchCombo();
            }
            for (const StageAreaDefinition& area : definition.StageAreas)
            {
                Item(editor, Kind::Area, area.Id, area.Id);
            }
            ImGui::TreePop();
        }
        RevealDuringSearch("Mechanisms");
        if (ImGui::TreeNodeEx("Mechanisms", ImGuiTreeNodeFlags_DefaultOpen))
        {
            if (ImGui::Button("Add mechanism"))
            {
                ImGui_StageMechanisms::AddRule(editor);
            }
            for (const StageMechanismDefinition& rule : definition.Mechanisms)
            {
                const auto* door = rule.ActionType == StageMechanismDefinition::Action::OpenDoor ? definition.FindObject(rule.TargetId) : nullptr;
                const std::string target = door ? door->Label() : rule.TargetId;
                Item(editor, Kind::Mechanism, rule.Id, rule.Id + " -> " + target, "condition enemies defeat door cutscene");
            }
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Markers"))
        {
            ImGui_StageMechanisms::DrawMarkers(editor);
            ImGui::TreePop();
        }
        ImGui::Unindent();
    }

    // カメラ、光源、環境のプロファイルで違うのは、置き場所と参照元だけ。
    template <typename Settings>
    struct ProfileList
    {
        Kind Type;
        const char* Label;
        // 検索だけに使う語。
        const char* Keywords;
        const char* NewName;
        std::map<std::string, Settings> SceneDefinition::*Profiles;
        std::string SceneDefinition::*DefaultId;
        std::string StageAreaDefinition::*AreaId;
    };
    constexpr ProfileList<AreaCameraSettings> kCameraProfiles = {Kind::CameraProfile, "Camera profiles###CameraProfiles",
        "camera fov yaw pitch arm orbit look ahead", "NewCamera",
        &SceneDefinition::CameraProfiles, &SceneDefinition::DefaultCameraProfileId, &StageAreaDefinition::CameraProfileId};
    constexpr ProfileList<AreaLightingSettings> kLightingProfiles = {Kind::LightingProfile, "Lighting profiles###LightingProfiles",
        "light ambient diffuse direction toon shadow color pitch sunset moonlight night daylight", "NewLighting",
        &SceneDefinition::LightingProfiles, &SceneDefinition::DefaultLightingProfileId, &StageAreaDefinition::LightingProfileId};
    constexpr ProfileList<AreaEnvironmentSettings> kEnvironmentProfiles = {Kind::EnvironmentProfile, "Environment profiles###EnvironmentProfiles",
        "environment skybox background fog dust noise night sand", "NewEnvironment",
        &SceneDefinition::EnvironmentProfiles, &SceneDefinition::DefaultEnvironmentProfileId, &StageAreaDefinition::EnvironmentProfileId};

    // 使っている場所。プロファイルを指定していない area は、ステージの既定を使う。
    template <typename Settings>
    std::vector<std::string> FindProfileUsers(const SceneDefinition& definition, const ProfileList<Settings>& list, const std::string& id)
    {
        std::vector<std::string> users;
        const std::string& defaultId = definition.*list.DefaultId;
        if (id == defaultId)
        {
            users.push_back("Stage default");
        }
        for (const StageAreaDefinition& area : definition.StageAreas)
        {
            const std::string& areaId = area.*list.AreaId;
            if (id == (areaId.empty() ? defaultId : areaId))
            {
                users.push_back(area.Id);
            }
        }
        return users;
    }

    template <typename Settings>
    void DrawProfileUsers(const SceneDefinition& definition, const ProfileList<Settings>& list, const std::string& id)
    {
        std::string users;
        for (const std::string& user : FindProfileUsers(definition, list, id))
        {
            users += (users.empty() ? "" : ", ") + user;
        }
        ImGui::TextWrapped("Used by: %s", users.empty() ? "(none)" : users.c_str());
    }

    template <typename Settings>
    void DrawProfileList(SceneEditor& editor, const ProfileList<Settings>& list)
    {
        RevealDuringSearch(list.Label);
        if (!ImGui::TreeNodeEx(list.Label, ImGuiTreeNodeFlags_DefaultOpen)) return;

        static ImGui_NamedList::State s_List;
        const SceneDefinition& definition = editor.GetDefinition();
        const EditorSelection& selection = editor.GetSelection();
        std::string selectedId = selection.Type == list.Type ? selection.Id : std::string{};
        const auto& profiles = definition.*list.Profiles;
        const ImGui_NamedList::Rules rules{
            .NewName = list.NewName,
            .FindUsers = [&](const std::string& id) { return FindProfileUsers(definition, list, id); },
        };
        const NamedList::Change change = ImGui_NamedList::DrawButtons(s_List, rules, profiles, selectedId);
        if (change.Type != NamedList::Action::None)
        {
            SceneDefinition next = definition;
            NamedList::ApplyChange(change, next.*list.Profiles, profiles.at(definition.*list.DefaultId), selectedId);
            // 参照は同じステージの中だけなので、その場で書き換える。
            if (change.Type == NamedList::Action::Rename)
            {
                if (next.*list.DefaultId == change.Name)
                {
                    next.*list.DefaultId = change.NewName;
                }
                for (StageAreaDefinition& area : next.StageAreas)
                {
                    if (area.*list.AreaId == change.Name)
                    {
                        area.*list.AreaId = change.NewName;
                    }
                }
            }
            std::string error;
            if (editor.SetDefinition(next, true, error))
            {
                editor.Select(list.Type, change.Type == NamedList::Action::Delete ? next.*list.DefaultId : selectedId);
            }
            editor.SetMessage(error);
        }
        for (const auto& [id, settings] : editor.GetDefinition().*list.Profiles)
        {
            Item(editor, list.Type, id, id, list.Keywords);
        }
        ImGui::TreePop();
    }

    void DrawStageProfiles(SceneEditor& editor)
    {
        RevealDuringSearch("Profiles");
        if (!ImGui::TreeNodeEx("Profiles", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_NoTreePushOnOpen)) return;

        ImGui::Indent();
        DrawProfileList(editor, kCameraProfiles);
        DrawProfileList(editor, kLightingProfiles);
        DrawProfileList(editor, kEnvironmentProfiles);
        ImGui::Unindent();
    }

    // 演出が使う敵の停止と、登録数の確認。遊びながら EnemyManager の動作を確かめる。
    void DrawEnemyControls(Game& game)
    {
        EnemyManager& enemies = game.GetEnemies();
        const bool isCombatEnabled = enemies.IsCombatEnabled();
        if (ImGui::Button(isCombatEnabled ? "Stop enemy combat" : "Resume enemy combat"))
        {
            enemies.SetCombatEnabled(!isCombatEnabled);
        }
        ImGui_Tooltip::Show("全ての敵の行動を中断して AI を止めます。もう一度押すと再開します。");
        const auto count = std::ranges::count_if(enemies.GetEntries(), [](const EnemyManager::Entry& entry) { return !entry.Enemy->IsDestroyRequested(); });
        ImGui::Text("Registered enemies: %d", static_cast<int>(count));
    }

    void DrawContents(SceneEditor& editor)
    {
        if (!ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Inspector) && !editor.GetMessage().empty())
        {
            ImGui::TextWrapped("%s", editor.GetMessage().c_str());
        }
        constexpr const char* kThisStageLabel = "This stage###ThisStage";
        RevealDuringSearch(kThisStageLabel);
        if (IsLocating(editor))
        {
            ImGui::SetNextItemOpen(true);
        }
        if (ImGui::CollapsingHeader(kThisStageLabel, ImGuiTreeNodeFlags_DefaultOpen))
        {
            DrawFiles(editor);
            if (editor.HasDefinition())
            {
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
                Item(editor, Kind::Stage, {}, "Stage settings",
                    "name default camera lighting clip near far movement rail weather wind rain snow sand particle skybox ground environment day night sunset blend");
                const SceneDefinition& definition = editor.GetDefinition();
                DrawSceneLayout(editor, definition);
                DrawStageProfiles(editor);
            }
        }
    }

    // ----- Inspector：Stage 頁 -----
    // 環境ごとの距離霧の設定。
    bool DrawDistanceFogFields(DistanceFogSettings& fog)
    {
        bool isChanged = ImGui::DragFloat("Fog start", &fog.Start, 0.5f, 0.0f, fog.End - 0.1f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui_Tooltip::Show("カメラからこの距離までは背景色を混ぜません。大きくすると手前がくっきり見えます。");
        isChanged |= ImGui::DragFloat("Fog end", &fog.End, 0.5f, fog.Start + 0.1f, 10000.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui_Tooltip::Show("背景色の割合が Fog strength に達する距離です。遠くの建物をもっと残したいときは大きくします。");
        isChanged |= ImGui::SliderFloat("Fog strength", &fog.Strength, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui_Tooltip::Show("遠景に背景色を混ぜる割合です。0 で距離霧なし、1 で Fog end より遠くは背景色だけになります。");
        return isChanged;
    }

    bool DrawStageWind(StageWindSettings& wind, StageWeather weather)
    {
        if (weather == StageWeather::None) return false;

        ImGui::SeparatorText("Stage Wind");
        ImGui_Tooltip::Show("ステージ全体で共通の風です。エリアで天気が変わっても風向きと風速は共通です。");
        constexpr auto kClamp = ImGuiSliderFlags_AlwaysClamp;
        bool isChanged = ImGui::DragFloat("Wind direction", &wind.DirectionDegrees, 0.5f, -360.0f, 360.0f, "%.1f deg", kClamp);
        ImGui_Tooltip::Show("風が進む向きです。0 度は +X、90 度は +Z、180 度は -X、270 度は -Z です。");
        isChanged |= ImGui::DragFloat("Wind speed", &wind.Speed, 0.1f, 0.0f, 100.0f, "%.2f", kClamp);
        ImGui_Tooltip::Show("毎秒進む距離です。0 にすると風による移動が止まります。粒子のばらつきや雨・雪の落下は残ります。",
            "風速に下の倍率を掛けます。粒子には新しく発生するものから反映されます。");
        if (weather == StageWeather::Sand)
        {
            isChanged |= ImGui::DragFloat("Dust noise influence", &wind.DustNoiseInfluence, 0.01f, 0.0f, 10.0f, "%.3f", kClamp);
            ImGui_Tooltip::Show("砂の模様が流れる速さの倍率です。1 で風速と同じ、0 で模様だけが止まります。");
            isChanged |= ImGui::DragFloat("Sand influence", &wind.SandInfluence, 0.005f, 0.0f, 10.0f, "%.3f", kClamp);
            ImGui_Tooltip::Show("地面と空中の砂粒が風に流される強さです。大きいほど遠くまで流れます。砂の模様には影響しません。");
        }
        else if (weather == StageWeather::Rain)
        {
            isChanged |= ImGui::DragFloat("Rain influence", &wind.RainInfluence, 0.001f, 0.0f, 10.0f, "%.3f", kClamp);
            ImGui_Tooltip::Show("雨粒が風に流される強さです。大きいほど雨が斜めに降ります。落下速度は変わりません。");
        }
        else if (weather == StageWeather::Snow)
        {
            isChanged |= ImGui::DragFloat("Snow influence", &wind.SnowInfluence, 0.001f, 0.0f, 10.0f, "%.3f", kClamp);
            ImGui_Tooltip::Show("雪が風に流される強さです。0 でも雪は少し揺れながら落ちます。");
        }
        return isChanged;
    }

    bool DrawSandParticles(SceneDefinition& definition)
    {
        ImGui::SeparatorText("Particle");
        ImGui_Tooltip::Show("天気に応じて砂粒、雨、雪が出ます。風の強さは Stage Wind で調整します。");
        const bool isChanged = ImGui::Checkbox("Enable sand particles", &definition.VisualEffects.IsWindParticlesEnabled);
        ImGui_Tooltip::Show("砂嵐のときに地面と空中の砂粒を表示します。オフにしても雨、雪、砂の模様は残ります。");
        return isChanged;
    }

    // 初めて有効にしたときだけ設定を作り、無効にしても調整値は残す。
    template<typename T>
    bool DrawEffectEnabled(const char* label, bool& isEnabled, std::optional<T>& settings)
    {
        bool isActive = settings.has_value() && isEnabled;
        if (!ImGui::Checkbox(label, &isActive)) return false;

        isEnabled = isActive;
        if (isEnabled && !settings)
        {
            settings.emplace();
        }
        return true;
    }

    bool DrawDistanceFog(AreaEnvironmentSettings& profile)
    {
        ImGui::SeparatorText("Distance Fog");
        ImGui_Tooltip::Show("遠くの地形や建物を背景色になじませます。高さや風の影響は受けません。");
        // 距離霧はこの環境の背景色を使う。
        if (!profile.BackgroundColor)
        {
            ImGui::TextDisabled("Add a background color to use distance fog.");
            return false;
        }
        bool isChanged = DrawEffectEnabled("Enable distance fog", profile.IsDistanceFogEnabled, profile.Fog.Distance);
        ImGui_Tooltip::Show("距離霧だけを切り替えます。オフにしても Height Fog と砂粒は残ります。");
        if (!profile.Fog.Distance) return isChanged;
        isChanged |= DrawDistanceFogFields(*profile.Fog.Distance);
        isChanged |= ImGui::ColorEdit3("Night distance fog", &profile.NightFog.x, ImGuiColorEditFlags_Float);
        return isChanged;
    }

    // 高度フォグの設定。
    bool DrawHeightFogFields(HeightFogSettings& heightFog)
    {
        bool isChanged = ImGui::ColorEdit3("Height fog color", &heightFog.Color.x, ImGuiColorEditFlags_Float);
        ImGui_Tooltip::Show("地表や地平線にかかる霧の色です。色見本をクリックすると色を選べます。");
        constexpr auto kClamp = ImGuiSliderFlags_AlwaysClamp;
        isChanged |= ImGui::DragFloat("Density", &heightFog.Density, 0.0001f, 0.0f, 1.0f, "%.5f", kClamp);
        ImGui_Tooltip::Show("距離が伸びるにつれて霧が濃くなる速さです。大きいほど近くからかすみ、0 で消えます。",
            "遠景の濃さに上限を付けたいときは Max opacity を調整します。");
        isChanged |= ImGui::DragFloat("Height falloff", &heightFog.HeightFalloff, 0.001f, 0.0f, 2.0f, "%.4f", kClamp);
        ImGui_Tooltip::Show("高い場所ほど霧を薄くします。大きいほど地表付近に集中し、0 で高さによる差がなくなります。");
        isChanged |= ImGui::DragFloat("Start distance", &heightFog.StartDistance, 0.1f, 0.0f, 1000.0f, "%.1f", kClamp);
        ImGui_Tooltip::Show("カメラから霧がかかり始めるまでの距離です。手前のキャラクターがかすむときは大きくします。");
        isChanged |= ImGui::SliderFloat("Max opacity", &heightFog.MaxOpacity, 0.0f, 1.0f, "%.3f", kClamp);
        ImGui_Tooltip::Show("霧が最も濃い場所で、景色をどこまで覆うかを決めます。0.3 なら最大 30％、0 で消えます。");
        isChanged |= ImGui::DragFloat("Sky distance", &heightFog.SkyDistance, 1.0f, 0.1f, 10000.0f, "%.1f", kClamp);
        ImGui_Tooltip::Show("空にだけ使う距離です。大きいほど地平線がかすみます。Start distance 以下で空の霧が消えます。");
        return isChanged;
    }

    bool DrawDustNoiseFields(DustNoiseSettings& noise)
    {
        constexpr auto kClamp = ImGuiSliderFlags_AlwaysClamp;
        bool isChanged = ImGui::ColorEdit3("Dust color", &noise.Color.x, ImGuiColorEditFlags_Float);
        ImGui_Tooltip::Show("流れる砂の模様だけの色です。地面と違う色にすると動きが見やすくなります。");
        isChanged |= ImGui::SliderFloat("Noise strength", &noise.Strength, 0.0f, 1.0f, "%.2f", kClamp);
        ImGui_Tooltip::Show("砂の模様が景色を覆う割合の上限です。0 で模様だけが消えます。");
        isChanged |= ImGui::DragFloat("Noise start distance", &noise.StartDistance, 0.1f, 0.0f, 1000.0f, "%.1f", kClamp);
        ImGui_Tooltip::Show("カメラからこの距離で模様が出始め、2 倍の距離で通常の濃さになります。0 で手前から表示します。");
        isChanged |= ImGui::DragFloat("Noise scale", &noise.Scale, 0.001f, 0.001f, 1.0f, "%.4f", kClamp);
        ImGui_Tooltip::Show("模様の細かさです。小さくすると大きな塊に、大きくすると細かい模様になります。");
        isChanged |= ImGui::DragFloat("Noise stretch", &noise.Stretch, 0.1f, 1.0f, 32.0f, "%.2f", kClamp);
        ImGui_Tooltip::Show("1 では縦横が同じ比率です。大きくすると風向きに沿った細い筋になります。");
        return isChanged;
    }

    bool DrawDustNoise(AreaEnvironmentSettings& profile)
    {
        ImGui::SeparatorText("Dust Noise");
        ImGui_Tooltip::Show("砂嵐のときに地形や建物の前を流れる砂の模様です。流れる速さは Stage Wind の Dust noise influence で調整します。");
        bool isChanged = DrawEffectEnabled("Enable dust noise", profile.IsDustNoiseEnabled, profile.Fog.DustNoise);
        ImGui_Tooltip::Show("流れる砂の模様だけを切り替えます。距離霧、高度フォグ、砂粒には影響しません。");
        if (!profile.Fog.DustNoise) return isChanged;
        isChanged |= DrawDustNoiseFields(*profile.Fog.DustNoise);
        isChanged |= ImGui::ColorEdit3("Night dust color", &profile.NightDust.x, ImGuiColorEditFlags_Float);
        return isChanged;
    }

    bool DrawHeightFog(AreaEnvironmentSettings& profile)
    {
        ImGui::SeparatorText("Height Fog");
        ImGui_Tooltip::Show("天気に関係なく地表付近や空にかかる霧です。高さによって濃さが変わります。");
        bool isChanged = DrawEffectEnabled("Enable height fog", profile.IsHeightFogEnabled, profile.Fog.HeightFog);
        ImGui_Tooltip::Show("高度フォグだけを切り替えます。設定を残したまま見た目を比較できます。");
        if (!profile.Fog.HeightFog) return isChanged;
        isChanged |= DrawHeightFogFields(*profile.Fog.HeightFog);
        isChanged |= ImGui::ColorEdit3("Night height fog", &profile.NightHeightFog.x, ImGuiColorEditFlags_Float);
        return isChanged;
    }

    bool DrawStageVisualEffects(SceneDefinition& definition)
    {
        bool isChanged = false;
        StageVisualEffectsSettings& effects = definition.VisualEffects;
        const bool hasTerrainBlend = std::any_of(definition.Objects.begin(), definition.Objects.end(),
            [](const SceneObjectDefinition& object) { return object.TerrainBlend.has_value(); });
        if (hasTerrainBlend)
        {
            ImGui::SeparatorText("Sand terrain");
            isChanged |= ImGui::Checkbox("Enable sand texture blend", &effects.IsTerrainTextureBlendEnabled);
            ImGui::SetItemTooltip("場所ごとに二種類の砂のテクスチャを混ぜ、同じ模様の繰り返しを目立ちにくくします。");
            isChanged |= ImGui::Checkbox("Enable distance texture scaling", &effects.IsTerrainDistanceDetailEnabled);
            ImGui::SetItemTooltip("遠くの砂の模様を大きくし、細かい模様の繰り返しを目立ちにくくします。");
            isChanged |= ImGui::Checkbox("Enable slope shading", &effects.IsTerrainSlopeShadeEnabled);
            ImGui::SetItemTooltip("光に背を向けた斜面を暗くし、砂丘の起伏を見やすくします。");
            isChanged |= ImGui::Checkbox("Enable terrain color variation", &effects.IsTerrainColorVariationEnabled);
            ImGui::SetItemTooltip("谷や尾根の高さと場所に応じて、砂の色に変化をつけます。");
            isChanged |= ImGui::Checkbox("Show footprints", &effects.IsFootprintsEnabled);
            ImGui::SetItemTooltip("キャラクターが歩いたり着地したりした跡を、砂の上に表示します。強さは Rendering & effects > Sand footprints（全ステージ共通）で変えます。");
        }
        const bool hasHeightFogSurface = std::any_of(definition.Objects.begin(), definition.Objects.end(),
            [](const SceneObjectDefinition& object) { return object.PlatformAtlas || object.Type == SceneObjectType::StageBuilding; });
        if (hasHeightFogSurface)
        {
            BuildingDustSettings& dust = effects.BuildingDust;
            ImGui::SeparatorText("Building dust");
            isChanged |= ImGui::SliderFloat("Wall dust opacity", &dust.SideStrength, 0.0f, 100.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("壁の砂の層の不透明度。0 で見えなくなり、100 で不透明。画像の透明な所は透けたまま。建物の図集を使う足場と建物に共通。");
            isChanged |= ImGui::SliderFloat("Top dust opacity", &dust.TopStrength, 0.0f, 100.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("上面の砂の層の不透明度。0 で見えなくなり、100 で不透明。");
            isChanged |= ImGui::DragFloat("Dust width", &dust.Width, 0.1f, 1.0f, 200.0f, "%.1f m", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("砂ぼこりの画像一枚が占める横幅。大きいほど模様が大きくなる。");
            isChanged |= ImGui::DragFloat("Dust height", &dust.Height, 0.1f, 1.0f, 200.0f, "%.1f m", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("壁の砂ぼこりの画像一枚が占める高さ。面の下端から測る。大きいほど根元の砂が高くなる。");
        }
        return isChanged;
    }

    bool SelectWeather(const char* label, std::optional<StageWeather>& weather, bool canInherit)
    {
        const char* preview = "Use stage default";
        for (const StageWeatherType& type : kStageWeatherTypes)
        {
            if (weather == type.Type)
            {
                preview = type.Label;
            }
        }
        if (!ImGui::BeginCombo(label, preview)) return false;
        const std::optional<StageWeather> previous = weather;
        if (canInherit && ImGui::Selectable("Use stage default", !weather))
        {
            weather.reset();
        }
        for (const StageWeatherType& type : kStageWeatherTypes)
        {
            if (ImGui::Selectable(type.Label, weather == type.Type))
            {
                weather = type.Type;
            }
        }
        ImGui::EndCombo();
        return weather != previous;
    }

    void DrawStage(SceneEditor& editor)
    {
        ImGui::SeparatorText("Stage");
        SceneDefinition definition = editor.GetDefinition();
        bool isChanged = EditText("Stage name", definition.Name);
        ImGui::SetItemTooltip("ステージの名前。保存ファイル名とは別の表示用の名前。");
        isChanged |= SelectProfile("Default camera", definition.CameraProfiles, definition.DefaultCameraProfileId, false);
        ImGui::SetItemTooltip("Area の外、またはカメラ profile を指定していない Area で使うカメラ設定。");
        isChanged |= SelectProfile("Default lighting", definition.LightingProfiles, definition.DefaultLightingProfileId, false);
        ImGui::SetItemTooltip("Area の外、または光源 profile を指定していない Area で使う光源と Toon の設定。");
        isChanged |= SelectProfile("Default environment", definition.EnvironmentProfiles, definition.DefaultEnvironmentProfileId, false);
        isChanged |= ImGui::DragFloat("Lighting blend seconds", &definition.LightingBlendSeconds, 0.05f, 0.0f, 30.0f, "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Area が切り替わる時、光源をこの秒数かけて移す。Area ごとに変えられる。0 で即時。");
        isChanged |= ImGui::DragFloat("Environment blend seconds", &definition.EnvironmentBlendSeconds, 0.05f, 0.0f, 30.0f,
            "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Area が切り替わる時、空と霧と天気をこの秒数かけて移す。Area ごとに変えられる。0 で即時。");
        ImGui::SeparatorText("Day / Night");
        DayNightSettings& cycle = definition.DayNight;
        isChanged |= ImGui::SliderFloat("Fade start (deg)", &cycle.StartDegrees, cycle.NightDegrees + 0.1f,
            90.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::SliderFloat("Full night (deg)", &cycle.NightDegrees, 0.0f,
            std::max(0.0f, cycle.StartDegrees - 0.1f), "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::TextDisabled("Skybox texture: %s", definition.SkyboxTexture.empty() ? "None" : definition.SkyboxTexture.c_str());
        if (ImGui::Button("Change skybox texture"))
        {
            ImGui::OpenPopup("Change skybox texture");
        }
        if (ImGui_ConfirmDialog::Begin("Change skybox texture"))
        {
            static std::string s_TexturePath;
            static std::string s_Error;
            if (ImGui::IsWindowAppearing())
            {
                s_TexturePath = definition.SkyboxTexture;
                s_Error.clear();
            }
            EditText("Cubemap path", s_TexturePath);
            ImGui::TextDisabled("Leave blank to clear. Changing the texture restarts this stage.");
            if (!s_Error.empty())
            {
                ImGui::TextWrapped("%s", s_Error.c_str());
            }
            if (ImGui_ConfirmDialog::DrawButtons("Apply and restart stage") == ImGui_ConfirmDialog::Result::Confirmed)
            {
                s_Error.clear();
                if (s_TexturePath.empty() || StageEnvironment::LoadSkybox(s_TexturePath, s_Error))
                {
                    definition.SkyboxTexture = s_TexturePath;
                    if (editor.SetDefinition(definition, true, s_Error))
                    {
                        editor.RequestStageRestart();
                        ImGui::CloseCurrentPopup();
                    }
                }
            }
            ImGui::EndPopup();
        }
        ImGui::SeparatorText("Default movement");
        ImGui::SetItemTooltip("Area の外で使う移動方式。Area 側で上書きできる。");
        isChanged |= DrawMovement(definition.DefaultMovementSettings);
        ImGui::SeparatorText("Initial camera & clipping");
        isChanged |= ImGui::DragFloat3("Initial camera position", &definition.CameraPosition.x, 0.05f);
        ImGui::SetItemTooltip("ステージ開始時のカメラ位置（ワールド座標）。開始後はゲームのカメラ制御が引き継ぐ。");
        isChanged |= ImGui::DragFloat3("Initial camera target", &definition.CameraTarget.x, 0.05f);
        ImGui::SetItemTooltip("ステージ開始時にカメラが向く注視点（ワールド座標）。");
        isChanged |= ImGui::DragFloat("Near clip", &definition.NearPlane, 0.01f, 0.001f, definition.FarPlane);
        ImGui::SetItemTooltip("カメラからこの距離より近いものは描画しない（ワールド単位）。\n小さすぎると深度の精度が落ち、ちらつきやすくなる。");
        isChanged |= ImGui::DragFloat("Far clip", &definition.FarPlane, 1.0f, definition.NearPlane, 1000000.0f);
        ImGui::SetItemTooltip("カメラからこの距離より遠いものは描画しない（ワールド単位）。");
        ImGui::SeparatorText("Weather");
        ImGui_Tooltip::Show("ステージの基本の天気です。エリアごとに天気だけを切り替えられます。");
        std::optional<StageWeather> weather = definition.DefaultWeather;
        if (SelectWeather("Default weather", weather, false))
        {
            definition.DefaultWeather = *weather;
            isChanged = true;
        }
        ImGui_Tooltip::Show("None は天気の粒子と砂の模様を消します。Blowing sand は砂、Rain は雨、Snow は雪です。霧は別に設定します。");
        isChanged |= DrawStageWind(definition.Wind, definition.DefaultWeather);
        if (definition.DefaultWeather == StageWeather::Sand)
        {
            isChanged |= DrawSandParticles(definition);
        }
        isChanged |= DrawStageVisualEffects(definition);
        if (isChanged)
        {
            std::string error;
            editor.SetDefinition(definition, true, error);
            editor.SetMessage(error);
        }
    }

    // ----- Inspector：Object 頁 -----
    bool DrawAtlasGrid(ID3D11ShaderResourceView& image, AtlasCellRect& rect, const char* faceName)
    {
        constexpr int kCells = PlatformAtlasSettings::kGridSize;
        const float availableWidth = ImGui::GetContentRegionAvail().x;
        const bool hasSidePreview = availableWidth >= 480.0f;
        const float reservedWidth = hasSidePreview ? 160.0f : 0.0f;
        const float width = std::clamp(availableWidth - reservedWidth, 1.0f, 384.0f);
        const float step = width / kCells;
        ImGui::InvisibleButton("Atlas grid", {width, width});
        const ImVec2 origin = ImGui::GetItemRectMin();
        const ImVec2 end = ImGui::GetItemRectMax();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        if (!draw) return false;
        draw->AddImage(&image, origin, end);
        for (int i = 1; i < kCells; ++i)
        {
            const float offset = step * i;
            draw->AddLine({origin.x + offset, origin.y}, {origin.x + offset, end.y}, IM_COL32(255, 255, 255, 100));
            draw->AddLine({origin.x, origin.y + offset}, {end.x, origin.y + offset}, IM_COL32(255, 255, 255, 100));
        }

        AtlasCellRect selection = rect;
        const bool isReleased = ImGui::IsItemDeactivated() && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
        if (ImGui::IsItemActive() || isReleased)
        {
            const auto cell = [step](float offset)
            {
                return static_cast<int>(std::clamp(offset / step, 0.0f, static_cast<float>(kCells - 1)));
            };
            const ImVec2 mouse = ImGui::GetMousePos();
            const int x1 = cell(mouse.x - origin.x), y1 = cell(mouse.y - origin.y);
            // ドラッグ中にパネルがスクロールしても開始マスを動かさない。
            static int s_StartColumn = 0;
            static int s_StartRow = 0;
            if (ImGui::IsItemActivated())
            {
                const ImVec2 start = ImGui::GetIO().MouseClickedPos[ImGuiMouseButton_Left];
                s_StartColumn = cell(start.x - origin.x);
                s_StartRow = cell(start.y - origin.y);
            }
            selection = {std::min(s_StartColumn, x1), std::min(s_StartRow, y1),
                std::max(s_StartColumn, x1), std::max(s_StartRow, y1)};
        }
        const ImVec2 lo{origin.x + selection.Left * step, origin.y + selection.Top * step};
        const ImVec2 hi{origin.x + (selection.Right + 1) * step, origin.y + (selection.Bottom + 1) * step};
        draw->AddRect(lo, hi, IM_COL32(255, 218, 60, 255), 0.0f, 0, 3.0f);
        if (hasSidePreview)
        {
            ImGui::SameLine();
        }
        ImGui::BeginGroup();
        ImGui::TextUnformatted(faceName);
        if (selection.Left == selection.Right && selection.Top == selection.Bottom)
        {
            ImGui::Text("Cell %c%d", 'A' + selection.Left, selection.Top + 1);
        }
        else
        {
            ImGui::Text("Cells %c%d to %c%d", 'A' + selection.Left, selection.Top + 1,
                'A' + selection.Right, selection.Bottom + 1);
        }
        const float columns = static_cast<float>(selection.Right - selection.Left + 1);
        const float rows = static_cast<float>(selection.Bottom - selection.Top + 1);
        const float previewSize = std::clamp(ImGui::GetContentRegionAvail().x, 1.0f, 128.0f);
        const float previewScale = previewSize / std::max(columns, rows);
        const ImVec2 uvMin{static_cast<float>(selection.Left) / kCells, static_cast<float>(selection.Top) / kCells};
        const ImVec2 uvMax{static_cast<float>(selection.Right + 1) / kCells, static_cast<float>(selection.Bottom + 1) / kCells};
        ImGui::Image(&image, {columns * previewScale, rows * previewScale}, uvMin, uvMax);
        ImGui::EndGroup();
        if (isReleased && selection != rect)
        {
            rect = selection;
            return true;
        }
        return false;
    }

    bool DrawPlatformAtlas(SceneObjectDefinition& object)
    {
        ImGui::PushID(object.Id.c_str());
        if (!ImGui::TreeNode("Building atlas"))
        {
            ImGui::PopID();
            return false;
        }
        bool isEnabled = object.PlatformAtlas.has_value();
        bool isChanged = ImGui::Checkbox("Use building atlas", &isEnabled);
        if (isChanged)
        {
            if (isEnabled)
            {
                object.PlatformAtlas.emplace();
            }
            else
            {
                object.PlatformAtlas.reset();
            }
        }
        if (isEnabled)
        {
            ImGui::SetNextItemWidth(100.0f);
            isChanged |= ImGui::DragFloat("Units per cell", &object.PlatformAtlas->UnitsPerCell,
                0.05f, 0.01f, 10000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("1 マスのワールド寸法。選択範囲全体をこの寸法に合わせて繰り返す。");
            static std::weak_ptr<const Texture> s_Atlas;
            std::shared_ptr<const Texture> texture = s_Atlas.lock();
            std::string error;
            if (!texture)
            {
                if (const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance())
                {
                    texture = resources->LoadTexture(PlatformAtlasSettings::kTexturePath, error, TextureSamplingMode::Raw);
                    s_Atlas = texture;
                }
            }
            ID3D11ShaderResourceView* image = texture ? texture->GetShaderResourceView() : nullptr;
            if (!image)
            {
                ImGui::TextWrapped("Atlas preview unavailable. %s", error.c_str());
            }
            else if (ImGui::BeginTabBar("Platform faces"))
            {
                if (ImGui::BeginTabItem("Top"))
                {
                    ImGui::PushID("Top");
                    isChanged |= DrawAtlasGrid(*image, object.PlatformAtlas->Top, "Top");
                    ImGui::PopID();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Sides and bottom"))
                {
                    ImGui::PushID("Sides");
                    isChanged |= DrawAtlasGrid(*image, object.PlatformAtlas->Sides, "Sides and bottom");
                    ImGui::PopID();
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
                ImGui::TextDisabled("Click a cell or drag a rectangle.");
            }
        }
        ImGui::TreePop();
        ImGui::PopID();
        return isChanged;
    }

    // 選択オブジェクトの現在座標、体力、移動・アニメーション状態を表示する。
    void DrawDiagnostics(const ObjectBase& object, const EnemyManager& enemies)
    {
        if (!ImGui::CollapsingHeader("Runtime diagnostics")) return;

        const Vector3& position = object.GetWorldPosition();
        ImGui::Text("Current position: %.3f, %.3f, %.3f", position.x, position.y, position.z);
        ImGui::Text("Active: %s", (object.IsActive()) ? "yes" : "no");
        if (const CharacterBase* character = dynamic_cast<const CharacterBase*>(&object))
        {
            ImGui::Text("Health: %d / %d", character->GetHealth(), character->GetMaxHealth());
        }
        if (dynamic_cast<const EnemyBase*>(&object))
        {
            const bool isRegistered = std::ranges::any_of(enemies.GetEntries(), [&object](const EnemyManager::Entry& entry) { return entry.Enemy.get() == &object; });
            ImGui::Text("Registered in EnemyManager: %s", isRegistered ? "yes" : "no");
        }
        if (const LucianCharacter* character = dynamic_cast<const LucianCharacter*>(&object))
        {
            const CharacterMovementComponent& movement = character->GetMovement();
            const Vector3 velocity = movement.GetVelocity();
            ImGui::Text("Grounded: %s", (movement.IsGrounded()) ? "yes" : "no");
            ImGui::Text("Velocity: %.3f, %.3f, %.3f", velocity.x, velocity.y, velocity.z);
            const LucianAnimationController& animationController = character->GetAnimationController();
            ImGui::Text("Action: %s (%.3f)", LucianAnimationController::GetAnimationStateName(animationController.GetAnimationState()), animationController.GetClipRatio());
            ImGui::Text("Displayed: %s (%.3f)", LucianAnimationController::GetAnimationStateName(animationController.GetDisplayAnimationState()), animationController.GetDisplayClipRatio());
        }
    }

    void DrawGroupScale(SceneEditor& editor, const Vector3& center)
    {
        static std::map<std::string, Transform> s_Initial;
        static Vector3 s_Center;
        static float s_Factor = 1.0f;
        static bool s_IsTyping = false;
        const float previous = s_Factor;
        const bool isChanged = ImGui::DragFloat("Uniform scale", &s_Factor, 0.01f, 0.001f, 1000.0f,
            "%.3f", ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::IsItemActivated())
        {
            s_Center = center;
            s_Initial.clear();
            for (const std::string& id : editor.GetSelectedObjectIds())
            {
                if (const auto* object = editor.GetDefinition().FindObject(id))
                {
                    s_Initial.emplace(id, object->InitialTransform);
                }
            }
        }
        // 文字入力中の「0」は反映せず、ドラッグ中も開始時の配置から倍率を計算する。
        if (ImGui::TempInputIsActive(ImGui::GetItemID()))
        {
            s_IsTyping = true;
        }
        const bool shouldApply = s_IsTyping ? ImGui::IsItemDeactivatedAfterEdit() && s_Factor != 1.0f : isChanged;
        if (shouldApply && !s_Initial.empty())
        {
            std::string error;
            if (!editor.TransformSelection(s_Center, {}, {}, s_Factor, error, &s_Initial))
            {
                s_Factor = previous;
            }
            editor.SetMessage(error);
        }
        if (!ImGui::IsItemActive())
        {
            s_Factor = 1.0f;
            s_IsTyping = false;
            s_Initial.clear();
        }
    }

    void DrawObjectGroup(SceneEditor& editor)
    {
        const auto& ids = editor.GetSelectedObjectIds();
        const SceneDefinition& definition = editor.GetDefinition();
        const bool hasPlayer = std::ranges::find(ids, definition.PlayerId) != ids.end();
        const bool canTilt = editor.CanTiltSelection();
        ImGui::Text("%zu objects selected", ids.size());
        ImGui::SeparatorText("Group transform");
        std::string error;
        const Vector3 center = ScenePlacementTool::GetSelectionCenter(editor);
        Vector3 position = center;
        if (ImGui::DragFloat3("Center XYZ", &position.x, 0.05f))
        {
            editor.TransformSelection(center, position - center, {}, 1.0f, error);
            editor.SetMessage(error);
        }

        // 回転中に外枠の中心が変わっても、ドラッグ開始時の中心を使う。
        static Vector3 s_Pivot;
        static Vector3 s_Degrees;
        const Vector3 previous = s_Degrees;
        const bool isRotating = canTilt ? ImGui::DragFloat3("Rotate XYZ (deg)", &s_Degrees.x, 0.5f) :
            ImGui::DragFloat("Rotate Y (deg)", &s_Degrees.y, 0.5f);
        if (ImGui::IsItemActivated())
        {
            s_Pivot = center;
        }
        if (isRotating)
        {
            const Vector3 delta = (s_Degrees - previous) * (DirectX::XM_PI / 180.0f);
            if (!editor.TransformSelection(s_Pivot, {}, delta, 1.0f, error))
            {
                s_Degrees = previous;
            }
            editor.SetMessage(error);
        }
        if (!ImGui::IsItemActive())
        {
            s_Degrees = {};
        }
        DrawGroupScale(editor, center);
        if (!canTilt)
        {
            ImGui::TextWrapped("Y rotation only: an object or its child must stay upright.");
        }
        ImGui::TextWrapped("Rotation and scale apply around the group center.");
        ImGui::SeparatorText("Manage");
        ImGui::BeginDisabled(hasPlayer);
        if (ImGui::Button("Duplicate selection"))
        {
            editor.DuplicateObjects(ids, error);
            editor.SetMessage(error);
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete selection"))
        {
            ImGui::OpenPopup("Delete objects");
        }
        ImGui::EndDisabled();
        if (hasPlayer)
        {
            ImGui::TextDisabled("Deselect the player to duplicate or delete.");
        }
        if (ImGui::BeginPopupModal("Delete objects", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::Text("Delete all %zu selected objects?", ids.size());
            if (ImGui::Button("Delete"))
            {
                editor.RemoveObjects(ids, error);
                editor.SetMessage(error);
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    // 選択したオブジェクトの配置・形状・外観と、キャラクター共通設定を編集する。
    void DrawObject(SceneEditor& editor, Game& game)
    {
        if (editor.GetSelectedObjectIds().size() > 1)
        {
            DrawObjectGroup(editor);
            return;
        }
        const SceneDefinition& definition = editor.GetDefinition();
        const std::string id = editor.GetSelection().Id;
        const SceneObjectDefinition* found = definition.FindObject(id);
        if (!found)
        {
            ImGui::TextDisabled("Object was removed.");
            return;
        }
        SceneObjectDefinition object = *found;
        const bool isPlayer = object.Id == definition.PlayerId;
        ImGui::Text("%s  #%s", ObjectTypeName(object.Type), object.Id.c_str());
        ImGui::PushID(id.c_str());
        if (EditText("Name", object.Name))
        {
            editor.RenameObject(id, object.Name);
            object.Name = found->Name;
        }
        ImGui::TextWrapped("Folder: %s", FolderPath(definition, object.FolderId).c_str());
        ImGui::PopID();
        bool isChanged = false;
        if (IsTerrainType(object.Type))
        {
            isChanged = ImGui::Checkbox("Collision enabled", &object.IsCollisionEnabled);
            ImGui::SetItemTooltip("オフにすると、キャラクターや弾、カメラの衝突・遮蔽判定から外れる。");
        }
        ImGui::BeginDisabled(isPlayer);
        std::string error;
        isChanged |= ImGui::Checkbox("Active", &object.IsActive);
        ImGui::EndDisabled();
        if (IsEnemyType(object.Type))
        {
            isChanged |= ImGui::Checkbox("Wait for summon", &object.IsSummoned);
            ImGui::SetItemTooltip("Hidden at the start. Appears when a mechanism rule or a cutscene summons it.\nPlace it in the air to drop it in.");
        }
        if (isPlayer)
        {
            ImGui::TextWrapped("One active player is required; it cannot be duplicated, deleted or disabled.");
        }
        if (isPlayer || IsEnemyType(object.Type))
        {
            ImGui::TextWrapped("Position is the saved spawn. Editing also moves the current character.");
        }
        if (object.Type == SceneObjectType::EnemyRobotFlying)
        {
            ImGui::TextWrapped("Place the robot above the floor. Its spawn Y is also its hover height.");
        }
        const auto* parentObject = definition.FindObject(object.ParentId);
        const std::string parentName = parentObject ? parentObject->Label() : "(World)";
        if (ImGui_SceneEditor::BeginSearchCombo("Transform parent", parentName.c_str()))
        {
            std::optional<std::string> parentId;
            if (ImGui_SceneEditor::SearchItem("(World)", object.ParentId.empty()))
            {
                parentId = "";
            }
            for (const SceneObjectDefinition& candidate : definition.Objects)
            {
                if (candidate.Id == id || !Transform::CanParent(candidate.InitialTransform.GetScale())) continue;
                if (ImGui_SceneEditor::SearchItem(candidate.Label().c_str(), candidate.Id == object.ParentId))
                {
                    parentId = candidate.Id;
                }
            }
            ImGui_SceneEditor::EndSearchCombo();
            if (parentId)
            {
                editor.ReparentSelection(*parentId, error);
                editor.SetMessage(error);
                return;
            }
        }
        ImGui::SeparatorText("Local Transform");
        auto scaleMode = ImGui_Transform::ScaleMode::XYZ;
        if (editor.RequiresUniformScale())
        {
            scaleMode = ImGui_Transform::ScaleMode::Uniform;
        }
        else if (object.Type == SceneObjectType::StageCylinder)
        {
            scaleMode = ImGui_Transform::ScaleMode::UniformXZ;
        }
        isChanged |= ImGui_Transform::Draw(object.InitialTransform, !editor.CanTiltSelection(), scaleMode);

        // ----- 形状 -----
        ImGui::SeparatorText("Original Size");
        switch (object.Type)
        {
        case SceneObjectType::StageBuilding:
            ImGui::Text("Building model %02d", object.BuildingIndex);
            break;
        case SceneObjectType::StageGround:
        {
            float size[] = {object.Size.x, object.Size.z};
            if (ImGui::DragFloat2("Width / depth", size, 0.05f, 0.01f, 10000.0f))
            {
                object.Size.x = size[0];
                object.Size.z = size[1];
                isChanged = true;
            }
            if (!object.Heightmap.empty())
            {
                ImGui::Text("Heightmap %s", object.Heightmap.c_str());
                isChanged |= ImGui::DragFloat("Max height", &object.Size.y, 0.05f, 0.01f, 1000.0f);
            }
            break;
        }
        case SceneObjectType::StageDoor:
        case SceneObjectType::StagePlatform:
        case SceneObjectType::Goal:
        case SceneObjectType::Checkpoint:
            isChanged |= ImGui::DragFloat3("Width / height / depth", &object.Size.x, 0.05f, 0.01f, 10000.0f);
            break;
        case SceneObjectType::StageCylinder:
            isChanged |= ImGui::DragFloat("Radius", &object.Radius, 0.05f, 0.01f, 10000.0f);
            isChanged |= ImGui::DragFloat("Height", &object.Size.y, 0.05f, 0.01f, 10000.0f);
            break;
        case SceneObjectType::StageRamp:
            isChanged |= ImGui::DragFloat("Width", &object.Size.x, 0.05f, 0.01f, 10000.0f);
            isChanged |= ImGui::DragFloat("Height", &object.Size.y, 0.05f, 0.01f, 10000.0f);
            isChanged |= ImGui::DragFloat("Bottom length", &object.BottomLength, 0.05f, 0.01f, 10000.0f);
            isChanged |= ImGui::DragFloat("Top length", &object.TopLength, 0.05f, 0.01f, object.BottomLength);
            isChanged |= ImGui::SliderFloat("Top position", &object.TopPosition, 0.0f, 1.0f);
            break;
        default: ImGui::TextDisabled("Geometry comes from the character model."); break;
        }

        // ----- 外観 -----
        const SceneObjectAppearanceSettings* defaults = game.GetSceneDefinitionApplier().GetDefaultAppearance(id);
        SceneObjectAppearanceSettings appearance = object.Appearance.value_or((defaults) ? *defaults : SceneObjectAppearanceSettings{});
        if (ImGui_ModelAppearance::Draw(appearance))
        {
            object.Appearance = appearance;
            isChanged = true;
        }
        if (ImGui::Button("Reset appearance"))
        {
            object.Appearance.reset();
            isChanged = true;
        }
        ImGui::SetItemTooltip("Tint をモデルの既定に戻す。配置と形状はそのまま。");
        if (object.Type == SceneObjectType::StagePlatform)
        {
            isChanged |= ImGui::Checkbox("Collision only", &object.IsCollisionOnly);
            ImGui::SetItemTooltip("当たり判定だけを残し、モデルや影を描かない。F2 で当たり判定を表示できる。");
        }
        if ((object.Type == SceneObjectType::StagePlatform || object.Type == SceneObjectType::StageDoor ||
            object.Type == SceneObjectType::StageRamp || object.Type == SceneObjectType::StageCylinder) && !object.IsCollisionOnly)
        {
            isChanged |= DrawPlatformAtlas(object);
        }
        // 共通設定はこの頁に置かず、それぞれの頁へ移る。
        const std::string outlineLabel = std::string("Edit outline (all ") + ObjectTypeName(object.Type) + ")";
        const bool isOutlineJump = ImGui::Button(outlineLabel.c_str());

        // ----- カメラ -----
        ImGui::SeparatorText("Camera interaction");
        ImGui::PushID("CameraInteraction");
        CameraInteractionSettings& interaction = object.CameraInteraction;
        const bool isGoal = object.Type == SceneObjectType::Goal || object.Type == SceneObjectType::Checkpoint;
        ImGui::BeginDisabled(!AllowsCameraQueries(object.Type) || !object.IsCollisionEnabled);
        isChanged |= ImGui::Checkbox("Camera collision", &interaction.IsCollisionEnabled);
        isChanged |= ImGui::Checkbox("Fade when occluding player", &interaction.IsOcclusionFadeEnabled);
        ImGui::EndDisabled();
        if (isPlayer)
        {
            ImGui::TextDisabled("The camera does not treat its own target as an obstacle.");
        }
        if (isGoal)
        {
            ImGui::TextDisabled("This sensor is ignored by the camera.");
        }
        AlphaDitherParams ditherDefaults;
        if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
        {
            ditherDefaults = renderer->GetDefaultAlphaDither();
        }
        if (isPlayer)
        {
            const std::shared_ptr<ObjectBase> current = game.GetSceneDefinitionApplier().FindObject(id);
            if (const std::shared_ptr<LucianCharacter> player = std::dynamic_pointer_cast<LucianCharacter>(current))
            {
                ditherDefaults = player->GetAlphaDitherParams();
            }
        }
        isChanged |= ImGui_ModelAppearance::DrawCameraDistanceFade("Distance fade", interaction, ditherDefaults);
        if (object.Door)
        {
            isChanged |= ImGui_StageMechanisms::DrawDoor(object, editor);
        }
        ImGui::PopID();
        if (isChanged)
        {
            editor.UpdateObject(object, error);
            editor.SetMessage(error);
        }
        if (isOutlineJump)
        {
            ImGui_GameSettings::FocusOutline(object.Type);
            return;
        }

        // ----- ゲーム機能 -----
        if (object.Type == SceneObjectType::StagePlatform && !object.IsCollisionOnly)
        {
            ImGui_StageMechanisms::DrawPlatformConversion(editor, object);
        }
        if (object.Type == SceneObjectType::Lucian)
        {
            ImGui::SeparatorText("Shared across stages");
            if (ImGui::Button("Player footsteps & foot IK"))
            {
                ImGui_GameSettings::Open(ImGui_GameSettings::Page::LucianFootsteps);
            }
            ImGui::SetItemTooltip("Opens Game Settings > Player > Footsteps & foot IK.");
            ImGui_SettingsBar::SameLineIfFits("Action Editor");
            if (ImGui::Button("Action Editor"))
            {
                ImGui_LucianAnimationEditor::Open();
            }
            ImGui::SetItemTooltip("Opens the Action Editor (actions, animations, blends).");
        }
        if (object.Type == SceneObjectType::EnemyRobotFlying || object.Type == SceneObjectType::EnemyRobotBoss)
        {
            ImGui::SeparatorText("Shared across stages");
            if (ImGui::Button("Edit all enemies of this type"))
            {
                ImGui_GameSettings::Open((object.Type == SceneObjectType::EnemyRobotFlying) ? ImGui_GameSettings::Page::EnemyFlying : ImGui_GameSettings::Page::EnemyBoss);
                return;
            }
        }
        if (object.Type == SceneObjectType::EnemyRobot || object.Type == SceneObjectType::EnemyRobotRanged)
        {
            ImGui::SeparatorText("Shared across stages");
            if (ImGui::Button("Edit all enemies of this type"))
            {
                ImGui_GameSettings::Open((object.Type == SceneObjectType::EnemyRobot) ? ImGui_GameSettings::Page::EnemyMelee : ImGui_GameSettings::Page::EnemyRanged);
                return;
            }
            ImGui::SeparatorText("Runtime only: selected enemy");
            // 演出から敵を指揮できるか確かめる。AI が動いていれば次の判断で上書きされる。
            using ActionState = EnemyRobotBase::ActionState;
            static constexpr std::array<std::pair<ActionState, const char*>, 6> kActions{{
                {ActionState::Idle, "Idle"}, {ActionState::Walk, "Walk"}, {ActionState::Run, "Run"},
                {ActionState::Shoot, "Shoot"}, {ActionState::ElectricAttack, "Electric attack"},
                {ActionState::JumpKick, "Jump kick"}}};
            static int s_ActionIndex = 0;
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
            ImGui::Combo("##EnemyAction", &s_ActionIndex, [](void*, int index) { return kActions[index].second; }, nullptr, static_cast<int>(kActions.size()));
            ImGui_SettingsBar::SameLineIfFits("Start action");
            if (ImGui::Button("Start action"))
            {
                const bool isStarted = game.GetEnemies().Command(id, kActions[s_ActionIndex].first);
                editor.SetMessage(isStarted ? "" : "This enemy cannot start that action now.");
            }
            ImGui_Tooltip::Show("EnemyManager 経由でこの敵に行動を始めさせます。遠距離型は Shoot、近接型は Electric attack と Jump kick が攻撃です。");
        }
        if (const std::shared_ptr<ObjectBase> live = game.GetSceneDefinitionApplier().FindObject(id))
        {
            DrawDiagnostics(*live, game.GetEnemies());
        }
        else
        {
            ImGui::TextWrapped("This object is not present in the running world. Its authored configuration is preserved.");
        }
        // 数値を調整中に誤って押さないよう、頁の最後に置く。
        ImGui::SeparatorText("Manage");
        ImGui::BeginDisabled(isPlayer);
        if (ImGui::Button("Duplicate"))
        {
            editor.DuplicateObject(id, error);
            editor.SetMessage(error);
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete"))
        {
            editor.RemoveObject(id, error);
            editor.SetMessage(error);
        }
        ImGui::EndDisabled();
    }

    // ----- Inspector：Area 頁 -----
    bool DrawRailPath(SceneEditor& editor, SceneDefinition& definition, StageAreaDefinition& area)
    {
        bool isChanged = false;
        const char* preview = area.RailPathId.empty() ? "Straight rail" : area.RailPathId.c_str();
        if (ImGui_SceneEditor::BeginSearchCombo("Rail path", preview))
        {
            if (ImGui_SceneEditor::SearchItem("Straight rail", area.RailPathId.empty()))
            {
                area.RailPathId.clear();
                isChanged = true;
            }
            for (const auto& [id, points] : definition.RailPaths)
            {
                if (ImGui_SceneEditor::SearchItem(id.c_str(), id == area.RailPathId))
                {
                    area.RailPathId = id;
                    isChanged = true;
                }
            }
            ImGui_SceneEditor::EndSearchCombo();
        }
        if (ImGui::Button("New rail path"))
        {
            const std::string baseId = area.Id + "_rail";
            std::string id = baseId;
            for (int suffix = 2; definition.RailPaths.contains(id); ++suffix)
            {
                id = baseId + "_" + std::to_string(suffix);
            }
            const Vector3 center = (area.Bounds.Min + area.Bounds.Max) * 0.5f;
            const Vector3 axis = area.MovementSettings.RailAxis;
            definition.RailPaths.emplace(id, std::vector<Vector3>{center - axis, center + axis});
            area.RailPathId = id;
            isChanged = true;
        }
        if (area.RailPathId.empty()) return isChanged;

        std::vector<Vector3>& points = definition.RailPaths.at(area.RailPathId);
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            const std::string label = "Point " + std::to_string(i + 1);
            isChanged |= ImGui::DragFloat3(label.c_str(), &points[i].x, 0.05f);
            if (editor.IsEnabled() && i > 0 && i + 1 < points.size())
            {
                ImGui::SameLine();
                if (ImGui::SmallButton("Round corner"))
                {
                    ScenePlacementTool& placement = editor.GetPlacementTool();
                    if (!placement.BeginRailCorner(area.Id, area.RailPathId, points, i))
                    {
                        editor.SetMessage("This point needs two non-collinear rail segments to round the corner.");
                    }
                }
            }
            ImGui::BeginDisabled(i == 0);
            if (ImGui::SmallButton("Up"))
            {
                std::swap(points[i], points[i - 1]);
                isChanged = true;
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(i + 1 == points.size());
            if (ImGui::SmallButton("Down"))
            {
                std::swap(points[i], points[i + 1]);
                isChanged = true;
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(points.size() <= 2);
            const bool isRemoved = ImGui::SmallButton("Remove point");
            ImGui::EndDisabled();
            ImGui::PopID();
            if (isRemoved)
            {
                points.erase(points.begin() + static_cast<std::ptrdiff_t>(i));
                isChanged = true;
                break;
            }
        }
        if (ImGui::Button("Add point"))
        {
            const Vector3 direction = points.back() - points[points.size() - 2];
            points.push_back(points.back() + direction);
            isChanged = true;
        }
        return isChanged;
    }

    void DrawArea(SceneEditor& editor)
    {
        const SceneDefinition& definition = editor.GetDefinition();
        const std::string id = editor.GetSelection().Id;
        const StageAreaDefinition* found = definition.FindArea(id);
        if (!found) return;

        StageAreaDefinition area = *found;
        std::string error;
        bool isChanged = ImGui::DragFloat3("Bounds min", &area.Bounds.Min.x, 0.05f);
        isChanged |= ImGui::DragFloat3("Bounds max", &area.Bounds.Max.x, 0.05f);
        isChanged |= ImGui::InputInt("Priority", &area.Priority);
        ImGui::TextDisabled("Highest priority wins; later areas win ties.");
        isChanged |= SelectWeather("Area weather", area.Weather, true);
        ImGui_Tooltip::Show("このエリアの天気です。Use stage default でステージの天気を使います。None でも高度フォグは残ります。");
        isChanged |= SelectProfile("Camera profile", definition.CameraProfiles, area.CameraProfileId, true);
        const bool isCameraJump = ImGui::Button("Edit camera profile");
        ImGui::SetItemTooltip("Edit this stage camera in Inspector. All areas using it share these settings.");
        isChanged |= SelectProfile("Lighting profile", definition.LightingProfiles, area.LightingProfileId, true);
        const bool isLightingJump = ImGui::Button("Edit lighting profile");
        isChanged |= SelectProfile("Environment profile", definition.EnvironmentProfiles, area.EnvironmentProfileId, true);
        const bool isEnvironmentJump = ImGui::Button("Edit environment profile");
        ImGui::TextWrapped("Editing a profile affects every area using it, including areas that inherit it from the stage.");
        bool hasOwnBlend = area.LightingBlendSeconds.has_value();
        if (ImGui::Checkbox("Own lighting blend time", &hasOwnBlend))
        {
            area.LightingBlendSeconds = hasOwnBlend ? std::optional<float>(definition.LightingBlendSeconds) : std::nullopt;
            isChanged = true;
        }
        ImGui::SetItemTooltip("この Area に入る時だけ、光源の漸変秒数を変えます。外すとステージの秒数を使います。");
        if (area.LightingBlendSeconds)
        {
            isChanged |= ImGui::DragFloat("Lighting blend seconds", &*area.LightingBlendSeconds, 0.05f, 0.0f, 30.0f, "%.2f",
                ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("この Area に入った時、光源をこの秒数かけて移す。0 で即時。");
        }
        bool hasEnvironmentTime = area.EnvironmentBlendSeconds.has_value();
        if (ImGui::Checkbox("Own environment blend time", &hasEnvironmentTime))
        {
            area.EnvironmentBlendSeconds = hasEnvironmentTime ? std::optional<float>(definition.EnvironmentBlendSeconds) : std::nullopt;
            isChanged = true;
        }
        if (area.EnvironmentBlendSeconds)
        {
            isChanged |= ImGui::DragFloat("Environment blend seconds", &*area.EnvironmentBlendSeconds, 0.05f, 0.0f, 30.0f,
                "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("この Area に入った時、空と霧と天気をこの秒数かけて移す。0 で即時。");
        }
        isChanged |= ImGui::Checkbox("Require grounded entry", &area.IsGroundedEntryRequired);
        ImGui::SetItemTooltip("接地して進入します。経路付きレールは端点を含む入口から入り、同じ経路ではジャンプ中も移動できます。");
        bool hasFlyingHeight = area.FlyingEnemyHeight.has_value();
        if (ImGui::Checkbox("Own flying enemy height", &hasFlyingHeight))
        {
            area.FlyingEnemyHeight = hasFlyingHeight ? std::optional<float>(0.5f) : std::nullopt;
            isChanged = true;
        }
        ImGui::SetItemTooltip("Flying enemies placed in this area hover this high above the ground below them.\nOff uses hoverHeightAboveGround in enemy_robot_flying.json.");
        if (area.FlyingEnemyHeight)
        {
            isChanged |= ImGui::DragFloat("Flying enemy height", &*area.FlyingEnemyHeight, 0.05f, 0.0f, 50.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        }
        isChanged |= DrawMovement(area.MovementSettings, !area.RailPathId.empty());
        if (area.MovementSettings.Mode == AreaMovementMode::Rail)
        {
            SceneDefinition next = definition;
            const bool isRailChanged = DrawRailPath(editor, next, area);
            if (isRailChanged || isChanged)
            {
                if (StageAreaDefinition* edited = next.FindArea(id))
                {
                    *edited = area;
                    editor.SetDefinition(next, true, error);
                    editor.SetMessage(error);
                }
            }
        }
        else if (isChanged)
        {
            editor.UpdateArea(area, error);
            editor.SetMessage(error);
        }
        editor.GetPlacementTool().DrawRailCornerControls(editor);
        // 移動先の頁は選択対象を変えるため、この頁の変更を反映してから開く。
        if (isCameraJump)
        {
            editor.Select(Kind::CameraProfile, area.CameraProfileId.empty() ? definition.DefaultCameraProfileId : area.CameraProfileId);
        }
        if (isLightingJump)
        {
            editor.Select(Kind::LightingProfile,
                (area.LightingProfileId.empty()) ? definition.DefaultLightingProfileId : area.LightingProfileId);
        }
        if (isEnvironmentJump)
        {
            const std::string& environmentId = area.EnvironmentProfileId.empty() ? definition.DefaultEnvironmentProfileId : area.EnvironmentProfileId;
            editor.Select(Kind::EnvironmentProfile, environmentId, area.Weather.value_or(definition.DefaultWeather));
        }
        // 数値を調整中に誤って押さないよう、頁の最後に置く。
        ImGui::SeparatorText("Manage");
        if (ImGui::Button("Duplicate"))
        {
            editor.DuplicateArea(id, error);
            editor.SetMessage(error);
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete"))
        {
            editor.RemoveArea(id, error);
            editor.SetMessage(error);
        }
    }

    // ----- カメラ、光源、環境のプロファイル -----
    bool DrawMoonlight(MoonlightSettings& moon)
    {
        ImGui::SeparatorText("Moonlight");
        constexpr auto kClamp = ImGuiSliderFlags_AlwaysClamp;
        constexpr auto kColor = ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR;
        bool isChanged = ImGui::SliderFloat("Moon yaw (deg)", &moon.MoonYawDegrees, -180.0f, 180.0f, "%.1f", kClamp);
        isChanged |= ImGui::SliderFloat("Moon pitch (deg)", &moon.MoonPitchDegrees, 0.0f, 90.0f, "%.1f", kClamp);
        isChanged |= ImGui::SliderFloat("Moon intensity", &moon.MoonIntensity, 0.0f, 2.0f, "%.3f", kClamp);
        isChanged |= ImGui::ColorEdit3("Moon color", &moon.MoonColor.x, kColor);
        isChanged |= ImGui::ColorEdit3("Night ambient", &moon.NightAmbient.x, kColor);
        isChanged |= ImGui::ColorEdit3("Night shadow color", &moon.NightShadow.x, kColor);
        return isChanged;
    }

    void DrawMissingProfile(SceneEditor& editor, const std::string& id)
    {
        ImGui::TextWrapped("Profile '%s' was not found. Select another profile in Scene Contents.", id.c_str());
        if (ImGui::Button("Back to stage settings"))
        {
            editor.Select(EditorSelection::Kind::Stage);
        }
    }

    void DrawProfile(SceneEditor& editor, bool isCamera)
    {
        SceneDefinition definition = editor.GetDefinition();
        const std::string id = editor.GetSelection().Id;
        ImGui::Text("%s profile: %s", (isCamera) ? "Camera" : "Lighting", id.c_str());
        ImGui::TextWrapped("Shared by referencing areas. Changes to the active profile appear immediately.");
        bool isChanged = false;
        if (isCamera)
        {
            const std::map<std::string, AreaCameraSettings>::iterator found = definition.CameraProfiles.find(id);
            if (found == definition.CameraProfiles.end())
            {
                DrawMissingProfile(editor, id);
                return;
            }

            DrawProfileUsers(definition, kCameraProfiles, id);
            isChanged = ImGui_AreaSettings::DrawCamera(found->second);
            if (ImGui::Button("Reset camera settings"))
            {
                found->second = AreaCameraSettings{};
                isChanged = true;
            }
        }
        else
        {
            const std::map<std::string, AreaLightingSettings>::iterator found = definition.LightingProfiles.find(id);
            if (found == definition.LightingProfiles.end())
            {
                DrawMissingProfile(editor, id);
                return;
            }

            DrawProfileUsers(definition, kLightingProfiles, id);
            isChanged = ImGui_AreaSettings::DrawLighting(found->second);
            const DayNightSettings& cycle = definition.DayNight;
            const float daylight = LightingBlender::GetDaylight(cycle, found->second.Directional.Direction);
            ImGui::Text("Profile daylight: %.1f%% (fade %.1f deg / night %.1f deg)",
                daylight * 100.0f, cycle.StartDegrees, cycle.NightDegrees);
            isChanged |= DrawMoonlight(found->second.Moonlight);
            if (ImGui::Button("Reset sunlight and Toon"))
            {
                found->second.Directional = {};
                found->second.Toon = {};
                isChanged = true;
            }
        }
        if (isChanged)
        {
            std::string error;
            editor.SetDefinition(definition, true, error);
            editor.SetMessage(error);
        }
    }

    void DrawEnvironmentProfile(SceneEditor& editor)
    {
        const EditorSelection& selection = editor.GetSelection();
        const std::string id = selection.Id;
        SceneDefinition definition = editor.GetDefinition();
        auto& profiles = definition.EnvironmentProfiles;
        const auto found = profiles.find(id);
        if (found == profiles.end())
        {
            DrawMissingProfile(editor, id);
            return;
        }

        AreaEnvironmentSettings& profile = found->second;
        ImGui::Text("Environment profile: %s", id.c_str());
        ImGui::TextWrapped("Changes affect every area using this profile.");
        DrawProfileUsers(definition, kEnvironmentProfiles, id);
        using Section = SceneEditor::EnvironmentSection;
        auto drawReset = [&editor](const char* label, Section section)
        {
            const bool isClicked = ImGui::Button(label);
            ImGui::SetItemTooltip("保存済みのステージからこの項目を復元します。他のプロファイルは変更しません。");
            if (!isClicked) return false;

            std::string error;
            editor.ResetEnvironment(section, error);
            editor.SetMessage(error);
            return true;
        };
        if (drawReset("Reset environment to saved", Section::Profile)) return;

        ImGui::SeparatorText("Sky");
        bool isChanged = false;
        if (!definition.SkyboxTexture.empty())
        {
            isChanged |= ImGui::Checkbox("Enable skybox", &profile.IsSkyboxEnabled);
        }
        if (profile.BackgroundColor)
        {
            isChanged |= ImGui::ColorEdit3("Background / distance fog", &profile.BackgroundColor->x, ImGuiColorEditFlags_Float);
        }
        else if (ImGui::Button("Add background color"))
        {
            const float* rgb = Renderer::kBackgroundColor;
            profile.BackgroundColor = ColorSpace::SrgbToLinear({rgb[0], rgb[1], rgb[2], 1.0f});
            isChanged = true;
        }
        isChanged |= ImGui::ColorEdit3("Night sky", &profile.NightSky.x, ImGuiColorEditFlags_Float);
        isChanged |= ImGui::SliderFloat("Night sky brightness", &profile.NightSkyBrightness, 0.0f, 2.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= DrawDistanceFog(profile);
        if (drawReset("Reset distance fog", Section::DistanceFog)) return;
        isChanged |= DrawHeightFog(profile);
        if (drawReset("Reset height fog", Section::HeightFog)) return;
        ImGui::SeparatorText("Night appearance");
        isChanged |= ImGui::SliderFloat("Sand / building saturation", &profile.NightSurfaceSaturation,
            0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        // 一覧から開いた場合だけ、表示する天気の項目を選べる。ステージの天気は変えない。
        static std::optional<StageWeather> s_PreviewWeather;
        if (!selection.AreaWeather)
        {
            SelectWeather("Weather preview", s_PreviewWeather, true);
            ImGui::SetItemTooltip("表示する設定項目だけを切り替えます。実際の天気は変わりません。");
        }
        const StageWeather weather = selection.AreaWeather.value_or(s_PreviewWeather.value_or(definition.DefaultWeather));
        if (weather == StageWeather::Sand)
        {
            isChanged |= ImGui::ColorEdit3("Night sand particle tint", &profile.NightSandTint.x, ImGuiColorEditFlags_Float);
            isChanged |= DrawDustNoise(profile);
            if (drawReset("Reset dust noise", Section::DustNoise)) return;
        }

        if (!isChanged) return;

        std::string error;
        editor.SetDefinition(definition, true, error);
        editor.SetMessage(error);
    }

    // 関卡の頁は、関卡を開いているときだけ描く。
    void DrawStagePage(SceneEditor& editor, Game& game, Kind kind)
    {
        if (!editor.HasDefinition())
        {
            ImGui::TextDisabled("Open a stage from Scene Contents.");
            return;
        }
        ImGui_SettingsBar::DrawInfo(editor.GetSourcePath().empty() ? "New stage (use Save as in Scene Contents)" : editor.GetSourcePath().c_str(),
            "This stage", "Live. Use Save stage in Scene Contents.");
        ImGui::Separator();
        switch (kind)
        {
        case Kind::Stage: DrawStage(editor); break;
        case Kind::Object: DrawObject(editor, game); break;
        case Kind::Area: DrawArea(editor); break;
        case Kind::CameraProfile: DrawProfile(editor, true); break;
        case Kind::LightingProfile: DrawProfile(editor, false); break;
        case Kind::EnvironmentProfile: DrawEnvironmentProfile(editor); break;
        case Kind::Mechanism: ImGui_StageMechanisms::DrawRule(editor); break;
        default: break;
        }
    }

}

// ===== 毎フレーム =====

void ImGui_SceneEditor::FocusInspector()
{
    s_IsInspectorFocusRequested = true;
}

void ImGui_SceneEditor::Draw(SceneEditor& editor, Game& game, bool isVisible)
{
    std::uint64_t characterId = 0;
    if (isVisible)
    {
        bool& isCombatOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::EnemyCombat);
        if (isCombatOpen)
        {
            ImGui::SetNextWindowSize(ImVec2(280.0f, 140.0f), ImGuiCond_FirstUseEver);
            if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::EnemyCombat), &isCombatOpen, ImGuiWindowFlags_HorizontalScrollbar))
            {
                ImGui::TextDisabled("Runtime only");
                DrawEnemyControls(game);
            }
            ImGui::End();
        }
        bool& isContents = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Stage);
        if (isContents)
        {
            if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Stage), &isContents, ImGuiWindowFlags_HorizontalScrollbar))
            {
                if (IsLocating(editor))
                {
                    s_Filter.Clear();
                }
                ImGui_SettingsBar::Search(s_Filter, "Objects, areas, profiles...", s_HasMatch, "No matching stage items.");
                ImGui::SetItemTooltip("Filter stage objects, areas, mechanisms and profiles.");
                if (ImGui::BeginChild("Stage contents", ImVec2(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
                {
                    s_HasMatch = false;
                    DrawContents(editor);
                }
                ImGui::EndChild();
            }
            ImGui::End();
        }
        bool& isInspector = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Inspector);
        // 一覧を二度押したら、Inspector を開いて前に出す。同じ場所の別の分頁に隠れていても切り替わる。
        if (std::exchange(s_IsInspectorFocusRequested, false))
        {
            isInspector = true;
            ImGui::SetNextWindowFocus();
        }
        if (isInspector)
        {
            if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Inspector), &isInspector, ImGuiWindowFlags_HorizontalScrollbar))
            {
                ImGui_SettingsBar::PushFieldWidth();
                if (editor.IsModified())
                {
                    ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "* Unsaved stage");
                }
                DrawStagePage(editor, game, editor.GetSelection().Type);
                if (!editor.GetMessage().empty())
                {
                    ImGui::Separator();
                    ImGui::TextWrapped("%s", editor.GetMessage().c_str());
                }
                ImGui::PopItemWidth();
            }
            ImGui::End();
        }
        ImGui_GameSettings::Draw(editor, game);
        ImGui_ParticleEffects::Draw(editor, game);
        ImGui_StageMechanisms::DrawCutsceneEditor(editor, game.GetSceneDefinitionApplier());
        // 共通設定なので、Lucian を選んでいなくても主役を編集対象にする。
        if (const std::shared_ptr<LucianCharacter> player = std::dynamic_pointer_cast<LucianCharacter>(game.GetSceneDefinitionApplier().GetPlayer()))
        {
            characterId = player->GetId();
        }
        if (editor.GetSelection().Type == Kind::Object)
        {
            if (const std::shared_ptr<ObjectBase> object = game.GetSceneDefinitionApplier().FindObject(editor.GetSelection().Id); object && dynamic_cast<LucianCharacter*>(object.get()))
            {
                characterId = object->GetId();
            }
        }
    }
    ImGui_LucianAnimationEditor::Draw(characterId, editor, isVisible);
}

namespace
{
    // 同時に開く候補一覧は一つ。開くたびに検索語とカーソルを初期化する。
    struct ComboSearch
    {
        char Text[128]{};
        int Cursor = 0;
        int Count = 0;
        bool IsScrolling = false;
        bool IsConfirmed = false;
    };
    ComboSearch s_Search;
}

bool ImGui_SceneEditor::BeginSearchCombo(const char* label, const char* preview)
{
    if (!ImGui::BeginCombo(label, preview, ImGuiComboFlags_HeightLarge)) return false;
    if (ImGui::IsWindowAppearing())
    {
        s_Search = {};
        ImGui::SetKeyboardFocusHere();
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
    {
        ImGui::CloseCurrentPopup();
        ImGui::EndCombo();
        return false;
    }
    ImGui::SetNextItemWidth(-1.0f);
    s_Search.IsConfirmed = ImGui::InputTextWithHint("##query", "Search name / ID", s_Search.Text,
        IM_ARRAYSIZE(s_Search.Text), ImGuiInputTextFlags_EnterReturnsTrue);
    const int previous = s_Search.Cursor;
    if (ImGui::IsItemEdited())
    {
        s_Search.Cursor = 0;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
    {
        ++s_Search.Cursor;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow))
    {
        --s_Search.Cursor;
    }
    s_Search.Cursor = std::clamp(s_Search.Cursor, 0, std::max(0, s_Search.Count - 1));
    s_Search.IsScrolling = previous != s_Search.Cursor || ImGui::IsItemEdited();
    s_Search.Count = 0;
    ImGui::BeginChild("##choices", ImVec2(0, ImGui::GetTextLineHeightWithSpacing() * 9.0f));
    return true;
}

bool ImGui_SceneEditor::SearchItem(const char* label, bool isSelected)
{
    if (s_Search.Text[0] != 0 && !ImStristr(label, nullptr, s_Search.Text, nullptr)) return false;
    const int index = s_Search.Count++;
    const bool isCursor = index == s_Search.Cursor;
    ImGui::PushID(index);
    const bool isChosen = ImGui::Selectable(label, isCursor || isSelected, ImGuiSelectableFlags_NoAutoClosePopups);
    if (isCursor && s_Search.IsScrolling)
    {
        ImGui::SetScrollHereY();
    }
    ImGui::PopID();
    if (!isChosen && !(isCursor && s_Search.IsConfirmed)) return false;
    ImGui::CloseCurrentPopup();
    return true;
}

void ImGui_SceneEditor::EndSearchCombo()
{
    if (s_Search.Count == 0)
    {
        ImGui::TextDisabled("No matches");
    }
    ImGui::EndChild();
    ImGui::EndCombo();
}
