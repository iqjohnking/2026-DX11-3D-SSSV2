#include "Tools/Editor/Scene/ImGui_SceneEditor.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>

#include <imgui.h>
#include <imgui_internal.h>

#include "Camera/CameraManager.h"
#include "Camera/GameplayCameraSettingsLoader.h"

#include "Core/Game.h"
#include "Object/Character/EnemyManager.h"
#include "Core/HitStop.h"
#include "Core/HitStopSettingsLoader.h"
#include "Core/PlayerHitFeedback.h"
#include "Core/PlayerHitFeedbackSettingsLoader.h"
#include "Core/JustEvadeFeedback.h"
#include "Core/JustEvadeFeedbackSettingsLoader.h"
#include "Core/SwordKillFeedback.h"
#include "Core/SwordKillFeedbackSettingsLoader.h"
#include "Graphics/Passes/FootprintSettingsLoader.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Settings/RenderingSettingsLoader.h"

#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/Terrain/StageBuilding.h"

#include "File/AssetPath.h"
#include "Resource/ResourceManager.h"

#include "Tools/Editor/Character/ImGui_CombatSettings.h"
#include "Tools/Editor/Character/ImGui_LucianAnimationEditor.h"
#include "Tools/Editor/Character/ImGui_LucianSettings.h"
#include "Tools/Editor/Rendering/ImGui_ModelAppearance.h"
#include "Tools/Editor/Rendering/ImGui_ParticleEffects.h"
#include "Tools/Editor/Rendering/ImGui_PostProcessSettings.h"
#include "Tools/Editor/Rendering/ImGui_ShadowSettings.h"
#include "Tools/Editor/Scene/ImGui_AreaSettings.h"
#include "Tools/Editor/Scene/ImGui_StageMechanisms.h"
#include "Tools/Editor/Scene/ImGui_Transform.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_SettingsBar.h"
#include "Tools/ImGui_ToolLayout.h"
#include "Tools/ImGui_Tooltip.h"

using namespace DirectX::SimpleMath;

// ===== 細部（Draw が呼ぶ各頁。無名名前空間は使う前に置く） =====

namespace
{
    // ----- 共通の部品 -----
    using Kind = EditorSelection::Kind;
    using BarAction = ImGui_SettingsBar::Action;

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
        if (ImGui::BeginCombo(label, preview))
        {
            if (canUseDefault && ImGui::Selectable("Scene default", selected.empty()))
            {
                selected.clear();
                isChanged = true;
            }
            for (const auto& [id, settings] : profiles)
            {
                (void)settings;
                if (ImGui::Selectable(id.c_str(), selected == id))
                {
                    selected = id;
                    isChanged = true;
                }
            }
            ImGui::EndCombo();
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

    const char* ObjectTypeName(SceneObjectType type)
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

    // 頁の対象範囲。物件、関卡、共通のどれを変えているかを頁の先頭で示す。
    void Scope(const char* text)
    {
        ImGui::TextDisabled("Scope: %s", text);
    }

    // ----- 頁をまたぐ状態 -----
    // Rendering 頁で開いて見せる外輪郭の種類。Types の添字、剣とドローンはその後ろ。無指定は -1。
    constexpr int kOutlineSword = static_cast<int>(kSceneObjectTypeCount);
    constexpr int kOutlineDrone = kOutlineSword + 1;
    int s_OutlineFocus = -1;

    // 遊戯カメラの共通設定は CameraManager が現在値を持つ。ここは未保存かどうかだけを覚える。
    bool s_IsGameplayCameraModified = false;
    bool s_IsHitStopModified = false;
    bool s_IsPlayerHitModified = false;
    bool s_IsSwordKillModified = false;
    bool s_IsJustEvadeModified = false;
    bool s_IsFootprintsModified = false;

    // ----- 左の一覧（Scene Contents） -----
    enum class FileAction { None, New, Load, SaveAs, RestoreUntitled };
    struct FileControls
    {
        std::string Path = "assets/stage/desert.json";
        std::string Source;
        std::string PendingPath;
        FileAction Pending = FileAction::None;
    };
    FileControls s_Files;
    ImGuiTextFilter s_Filter;

    void ExecuteFileAction(SceneEditor& editor)
    {
        std::string message;
        const FileAction action = s_Files.Pending;
        s_Files.Pending = FileAction::None;
        if (action == FileAction::New)
        {
            editor.NewStage();
            editor.SetStageFileMessage("Created a new stage draft; rebuilding the world.");
            s_Files.Path = "assets/stage/new_stage.json";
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
            s_Files.Path = "assets/stage/new_stage.json";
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
        bool isConfirm = editor.IsModified() && (action == FileAction::New || action == FileAction::Load || action == FileAction::RestoreUntitled);
        if (action == FileAction::SaveAs && s_Files.PendingPath != editor.GetSourcePath())
        {
            std::string resolved, message;
            if (!AssetPath::Resolve(s_Files.PendingPath, resolved, message))
            {
                editor.SetStageFileMessage(message);
                s_Files.Pending = FileAction::None;
                return;
            }
            std::error_code error;
            isConfirm = std::filesystem::exists(std::filesystem::path(std::u8string(resolved.begin(), resolved.end())), error);
            if (error)
            {
                editor.SetStageFileMessage(error.message());
                s_Files.Pending = FileAction::None;
                return;
            }
        }
        if (isConfirm)
        {
            ImGui::OpenPopup("Confirm stage file action");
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
        if (ImGui::BeginCombo("Stage files", "assets/stage/*.json"))
        {
            std::string resolved, message;
            if (AssetPath::Resolve("assets/stage", resolved, message))
            {
                std::error_code error;
                std::filesystem::directory_iterator files(std::filesystem::path(std::u8string(resolved.begin(), resolved.end())), error);
                const std::filesystem::directory_iterator end;
                for (; !error && files != end; files.increment(error))
                {
                    if (!files->is_regular_file(error) || files->path().extension() != L".json")
                    {
                        continue;
                    }
                    const std::u8string utf8 = files->path().filename().u8string();
                    const std::string name(utf8.begin(), utf8.end());
                    if (ImGui::Selectable(name.c_str()))
                    {
                        s_Files.Path = "assets/stage/" + name;
                    }
                }
                if (error)
                {
                    ImGui::TextWrapped("%s", error.message().c_str());
                }
            }
            else
            {
                ImGui::TextWrapped("%s", message.c_str());
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("New stage"))
        {
            RequestFileAction(editor, FileAction::New);
        }
        ImGui::SameLine();
        if (ImGui::Button("Open"))
        {
            RequestFileAction(editor, FileAction::Load);
        }
        if (editor.HasUntitledDraft() && ImGui::Button("Restore unsaved new stage"))
        {
            RequestFileAction(editor, FileAction::RestoreUntitled);
        }
        ImGui::BeginDisabled(!editor.HasDefinition());
        if (ImGui::Button("Save"))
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
        ImGui::SameLine();
        if (ImGui::Button("Save as"))
        {
            RequestFileAction(editor, FileAction::SaveAs);
        }
        ImGui::EndDisabled();
        if (ImGui::BeginPopupModal("Confirm stage file action", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted((s_Files.Pending == FileAction::SaveAs) ? "Replace the existing JSON file?" : "Discard unsaved stage changes?");
            if (ImGui::Button("Continue"))
            {
                ExecuteFileAction(editor);
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                s_Files.Pending = FileAction::None;
                ImGui::CloseCurrentPopup();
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

    void DrawSceneLayout(SceneEditor& editor, const SceneDefinition& definition)
    {
        RevealDuringSearch("Scene layout");
        // 見た目だけを一段下げ、移動前からある一覧の ID を保つ。
        if (!ImGui::TreeNodeEx("Scene layout", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_NoTreePushOnOpen)) return;

        ImGui::Indent();
        RevealDuringSearch("Objects");
        if (ImGui::TreeNodeEx("Objects", ImGuiTreeNodeFlags_DefaultOpen))
        {
            if (!s_Filter.IsActive())
            {
                static int s_ObjectType = 0;
                ImGui::Combo("New type", &s_ObjectType, "Ground\0Platform\0Ramp\0Cylinder\0Enemy Robot (Melee)\0Enemy Robot (Ranged)\0Goal\0Building\0Door\0Enemy Robot (Flying)\0Checkpoint\0Enemy Robot (Boss)\0");
                static int s_BuildingIndex = 1;
                if (s_ObjectType == 7) ImGui::SliderInt("Building model", &s_BuildingIndex, 1, StageBuilding::kModelCount);
                // 一覧は Lucian を飛ばすため、それ以降の項目は種類の値を一つずらす。
                const SceneObjectType newType = (s_ObjectType >= 4) ? static_cast<SceneObjectType>(s_ObjectType + 1) : static_cast<SceneObjectType>(s_ObjectType);
                if (ImGui::Button("Add object"))
                {
                    std::string error;
                    editor.AddObject(newType, error, s_BuildingIndex);
                    editor.SetMessage(error);
                }
                ImGui::SameLine();
                ImGui::BeginDisabled(!editor.IsEnabled());
                if (ImGui::Button("Place with mouse"))
                {
                    editor.GetPlacementTool().BeginPlacement(newType, s_BuildingIndex);
                }
                ImGui::EndDisabled();
                ImGui::SetItemTooltip("F1 must be on. Grid and snap are in Placement (F1) below.");
                // 配置全体の設定。物件ごとの頁には置かない。
                if (ImGui::TreeNode("Placement (F1)"))
                {
                    if (editor.IsEnabled())
                    {
                        editor.GetPlacementTool().DrawControls(editor);
                    }
                    else
                    {
                        ImGui::TextDisabled("Press F1 to use placement tools.");
                    }
                    ImGui::TreePop();
                }
            }
            for (const SceneObjectDefinition& object : definition.Objects)
            {
                Item(editor, Kind::Object, object.Id, object.Id + " (" + ObjectTypeName(object.Type) + ")" + ((object.IsActive) ? "" : " [inactive]") + (object.IsSummoned ? " [summon]" : ""));
            }
            ImGui::TreePop();
        }
        RevealDuringSearch("Areas");
        if (ImGui::TreeNodeEx("Areas", ImGuiTreeNodeFlags_DefaultOpen))
        {
            if (!s_Filter.IsActive() && ImGui::Button("Add area"))
            {
                editor.AddArea();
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
            if (!s_Filter.IsActive() && ImGui::Button("Add mechanism"))
            {
                ImGui_StageMechanisms::AddRule(editor);
            }
            for (const StageMechanismDefinition& rule : definition.Mechanisms)
            {
                Item(editor, Kind::Mechanism, rule.Id, rule.Id + " -> " + rule.TargetId, "condition enemies defeat door cutscene");
            }
            ImGui::TreePop();
        }
        RevealDuringSearch("Cutscenes");
        if (ImGui::TreeNodeEx("Cutscenes", ImGuiTreeNodeFlags_DefaultOpen))
        {
            if (!s_Filter.IsActive() && ImGui::Button("Add cutscene"))
            {
                ImGui_StageMechanisms::AddCutscene(editor);
            }
            for (const std::string& cutscene : ImGui_StageMechanisms::ListCutscenes())
            {
                Item(editor, Kind::Cutscene, cutscene, cutscene, "cutscene camera timeline event fade skip victory");
            }
            ImGui::TreePop();
        }
        ImGui::Unindent();
    }

    void DrawStageProfiles(SceneEditor& editor, const SceneDefinition& definition)
    {
        RevealDuringSearch("Profiles");
        if (!ImGui::TreeNodeEx("Profiles", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_NoTreePushOnOpen)) return;

        ImGui::Indent();
        constexpr const char* kCameraProfilesLabel = "Camera profiles###CameraProfiles";
        RevealDuringSearch(kCameraProfilesLabel);
        if (ImGui::TreeNodeEx(kCameraProfilesLabel, ImGuiTreeNodeFlags_DefaultOpen))
        {
            for (const auto& [id, settings] : definition.CameraProfiles)
            {
                (void)settings;
                Item(editor, Kind::CameraProfile, id, id, "camera fov yaw pitch arm orbit look ahead");
            }
            ImGui::TreePop();
        }
        constexpr const char* kLightingProfilesLabel = "Lighting profiles###LightingProfiles";
        RevealDuringSearch(kLightingProfilesLabel);
        if (ImGui::TreeNodeEx(kLightingProfilesLabel, ImGuiTreeNodeFlags_DefaultOpen))
        {
            for (const auto& [id, settings] : definition.LightingProfiles)
            {
                (void)settings;
                Item(editor, Kind::LightingProfile, id, id, "light ambient diffuse direction toon shadow color");
            }
            ImGui::TreePop();
        }
        ImGui::Unindent();
    }

    // 検索付きの配置一覧を描き、Inspector の選択対象を切り替える。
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
        ImGui::SameLine();
        const auto count = std::ranges::count_if(enemies.GetEntries(), [](const EnemyManager::Entry& entry) { return !entry.Enemy->IsDestroyRequested(); });
        ImGui::Text("Registered enemies: %d", static_cast<int>(count));
    }

    void DrawContents(SceneEditor& editor, Game& game)
    {
        s_Filter.Draw("Search", -1.0f);
        ImGui::SetItemTooltip("Filters by name and by the settings each page contains (e.g. shadow, outline, drone).");
        Item(editor, Kind::LocalDisplay, {}, "Local display", "window mode borderless resolution frame rate fps limit display");
        ImGui::Spacing();
        if (!ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Inspector) && !editor.GetMessage().empty())
        {
            ImGui::TextWrapped("%s", editor.GetMessage().c_str());
        }
        constexpr const char* kThisStageLabel = "This stage###ThisStage";
        RevealDuringSearch(kThisStageLabel);
        if (ImGui::CollapsingHeader(kThisStageLabel, ImGuiTreeNodeFlags_DefaultOpen))
        {
            DrawFiles(editor);
            DrawEnemyControls(game);
            if (editor.HasDefinition())
            {
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::Spacing();
                Item(editor, Kind::Stage, {}, "Stage settings",
                    "name default camera lighting clip near far movement rail fog dust veil sky ground environment");
                const SceneDefinition& definition = editor.GetDefinition();
                DrawSceneLayout(editor, definition);
                DrawStageProfiles(editor, definition);
            }
        }
        // 関卡をまたいで共用する設定。それぞれの頁の Save で、その設定ファイルへ保存する。
        constexpr const char* kSharedSettingsLabel = "Shared game settings";
        ImGui::SetNextItemStorageID(ImGui::GetID("Shared settings (all stages)"));
        RevealDuringSearch(kSharedSettingsLabel);
        if (ImGui::CollapsingHeader(kSharedSettingsLabel, ImGuiTreeNodeFlags_DefaultOpen))
        {
            // Lucian の設定はすべて Lucian Editor にある。ここは選択状態を持たず、その窓を開くだけ。
            if (s_Filter.PassFilter("Player (Lucian)") || s_Filter.PassFilter(
                "lucian player face sdf shadow dither fade drone bullet camera actions animations transitions blends afterimage sword trail refraction distortion body skirt cloth ear spring lock target framing evade foot ik"))
            {
                const bool isLucianModified = editor.IsLucianModified() || editor.IsDroneBulletCameraModified() || editor.IsAnimationModified() ||
                    editor.GetCharacterSettingsEditor().IsActionSettingsModified || editor.GetCharacterSettingsEditor().IsAnimationDefinitionsModified ||
                    ImGui_LucianSettings::IsSecondaryMotionModified() || ImGui_LucianSettings::IsAfterimageModified() ||
                    ImGui_LucianSettings::IsSwordTrailModified() || ImGui_LucianSettings::IsCombatModified();
                if (ImGui::Selectable(isLucianModified ? "Player (Lucian) *###PlayerLucian" : "Player (Lucian)###PlayerLucian"))
                {
                    ImGui_LucianAnimationEditor::Open();
                }
                ImGui::SetItemTooltip("Opens the Lucian Editor window (combat, appearance, actions, animations, body).");
            }
            RevealDuringSearch("Enemies & bullets");
            if (ImGui::TreeNodeEx("Enemies & bullets", ImGuiTreeNodeFlags_DefaultOpen))
            {
                Item(editor, Kind::EnemyMelee, {}, "Melee robot",
                    "enemy robot melee health body walk speed detection range stop distance electric attack discharge charge damage knockback",
                    ImGui_CombatSettings::IsEnemyMeleeModified());
                Item(editor, Kind::EnemyRanged, {}, "Ranged robot",
                    "enemy robot ranged health body walk retreat speed detection range shooting attack range cooldown aim muzzle pattern damage",
                    ImGui_CombatSettings::IsEnemyRangedModified());
                Item(editor, Kind::EnemyAnimations, {}, "Enemy animations",
                    "enemy robot animation clip file loop playback speed blend event shoot damage death",
                    ImGui_CombatSettings::IsEnemyAnimationsModified());
                Item(editor, Kind::Bullets, {}, "Bullets (patterns / styles)",
                    "bullet pattern style count spread waves aim speed lifetime radius color rim noise highlight blend additive hit effect",
                    ImGui_CombatSettings::IsBulletsModified());
                ImGui::TreePop();
            }
            RevealDuringSearch("Combat feel");
            if (ImGui::TreeNodeEx("Combat feel", ImGuiTreeNodeFlags_DefaultOpen))
            {
                Item(editor, Kind::HitStop, {}, "Hit stop", "hit stop freeze impact light medium heavy time player enemy glitch hud shake invincible death dolly zoom sword kill radial blur just evade ripple",
                    s_IsHitStopModified || s_IsPlayerHitModified || s_IsSwordKillModified || s_IsJustEvadeModified);
                // 値は Lucian の頁にあるので、ここは選択状態を持たない跳び先だけ。
                if (s_Filter.PassFilter("Just evade slow motion -> Lucian Editor time scale"))
                {
                    if (ImGui::Selectable("Just evade slow motion -> Lucian Editor"))
                    {
                        ImGui_LucianAnimationEditor::Open(ImGui_LucianAnimationEditor::Tab::Combat);
                        ImGui_LucianSettings::RequestJustEvadeFocus();
                    }
                    ImGui::SetItemTooltip("Slow motion after a successful just evade. Saved in lucian.json; opens Just Evade on the Combat tab of the Lucian Editor.");
                }
                ImGui::TreePop();
            }
            RevealDuringSearch("Camera");
            if (ImGui::TreeNodeEx("Camera", ImGuiTreeNodeFlags_DefaultOpen))
            {
                Item(editor, Kind::CameraOcclusion, {}, "Camera occlusion fade",
                    "camera occlusion fade opacity transparent wall block see through", s_IsGameplayCameraModified);
                Item(editor, Kind::HitCameraShake, {}, "Hit camera shake", "camera hit shake amplitude duration cycles medium heavy",
                    s_IsGameplayCameraModified);
                ImGui::TreePop();
            }
            RevealDuringSearch("Rendering & effects");
            if (ImGui::TreeNodeEx("Rendering & effects", ImGuiTreeNodeFlags_DefaultOpen))
            {
                Item(editor, Kind::Rendering, {}, "Rendering",
                    "rendering shadow csm bloom tone mapping exposure color grading contrast saturation fxaa outline",
                    editor.IsRenderingModified() || editor.IsOutlineModified());
                Item(editor, Kind::Particles, {}, "Particle effects",
                    "particle effect vfx emitter lifetime scale color fade velocity drag texture atlas mesh reload preview play dash shock spark fire smoke electric explosion",
                    ImGui_ParticleEffects::IsModified());
                Item(editor, Kind::Footprints, {}, "Sand footprints", "footprint sand trail track dent depth rim darken", s_IsFootprintsModified);
                ImGui::TreePop();
            }
        }
    }

    // ----- Inspector：Stage 頁 -----
    // 距離霧の数値。関卡と光源 profile の上書きで共用する。
    bool DrawDistanceFogFields(DistanceFogSettings& fog)
    {
        bool isChanged = ImGui::DragFloat("Fog start", &fog.Start, 0.5f, 0.0f, fog.End - 0.1f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui_Tooltip::Show("カメラからこの距離（ワールド単位）で霧がかかり始める。");
        isChanged |= ImGui::DragFloat("Fog end", &fog.End, 0.5f, fog.Start + 0.1f, 10000.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui_Tooltip::Show("この距離で霧の濃さが Fog strength に達する。");
        isChanged |= ImGui::SliderFloat("Fog strength", &fog.Strength, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui_Tooltip::Show("遠くで背景色へ混ぜる最大の割合。0 で霧なし。");
        return isChanged;
    }

    // 遠景の砂塵の数値。風の向きを使うため、wind がある関卡だけで表示する。
    bool DrawFogDustFields(DistanceFogSettings& fog)
    {
        bool isChanged = ImGui::SliderFloat("Dust strength", &fog.DustStrength, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui_Tooltip::Show("霧の濃さを、風下へ流れる雑音で上下させる幅。0 で砂塵なし。霧のかかる所だけに見える。");
        isChanged |= ImGui::DragFloat("Dust scale", &fog.DustScale, 0.001f, 0.005f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui_Tooltip::Show("砂塵の塊の細かさ。大きいほど塊が小さい（0.03 で約 33 単位の塊）。砂塵を使う時は 0 にできない。");
        if (fog.DustStrength > 0.0f && fog.DustScale <= 0.0f)
        {
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "Set Dust scale to use dust.");
        }
        isChanged |= ImGui::DragFloat("Dust speed", &fog.DustSpeed, 0.1f, 0.0f, 50.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui_Tooltip::Show("砂塵が風下へ流れる速さ（ワールド単位/秒）。");
        return isChanged;
    }

    // 距離霧と遠景の砂塵。値はすぐ画面に出る。霧の追加・削除はファイルで行う（色に backgroundColor が要るため）。
    bool DrawDistanceFog(SceneDefinition& definition)
    {
        ImGui::SeparatorText("Distance fog");
        if (!definition.DistanceFog)
        {
            ImGui::TextDisabled("No distanceFog in this stage file (it also needs backgroundColor).");
            return false;
        }
        DistanceFogSettings& fog = *definition.DistanceFog;
        bool isChanged = ImGui::Checkbox("Enable distance fog", &definition.VisualEffects.IsDistanceFogEnabled);
        ImGui_Tooltip::Show("カメラから遠い物ほど背景色になじませ、奥行きを出します。");
        isChanged |= DrawDistanceFogFields(fog);
        if (!definition.Wind)
        {
            ImGui::TextDisabled("Dust needs a level wind (its flow direction).");
            return isChanged;
        }
        isChanged |= ImGui::Checkbox("Enable fog dust", &definition.VisualEffects.IsFogDustEnabled);
        ImGui_Tooltip::Show("風に流れる砂ぼこりで、遠くの霧の濃さにむらをつけます。距離霧が有効なときに表示されます。");
        isChanged |= DrawFogDustFields(fog);
        return isChanged;
    }

    // 紗幕の数値。関卡と光源 profile の上書きで共用する。
    bool DrawDustVeilFields(DustVeilSettings& veil)
    {
        bool isChanged = ImGui::ColorEdit3("Veil color", &veil.Color.x, ImGuiColorEditFlags_Float);
        ImGui::SetItemTooltip("紗幕の色（リニア値）。霧より少し明るい砂色にすると空気中の砂に見える。");
        isChanged |= ImGui::SliderFloat("Veil strength", &veil.Strength, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("最も濃い所で色を混ぜる割合。0 で紗幕なし。");
        isChanged |= ImGui::DragFloat("Veil height", &veil.Height, 0.1f, 0.5f, 50.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("層の厚さ（ワールド単位）。この高さごとに薄くなる。大きいほど高い所まで霞む。");
        isChanged |= ImGui::DragFloat("Veil start", &veil.Start, 0.1f, 0.0f, 100.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("カメラからこの距離より近い所には掛けない（2 倍の距離で全量）。");
        isChanged |= ImGui::DragFloat("Veil streak scale", &veil.StreakScale, 0.001f, 0.005f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("筋の細かさ。大きいほど筋が短く細い（横は風向きの 4 倍細かい）。");
        isChanged |= ImGui::DragFloat("Veil speed", &veil.Speed, 0.1f, 0.0f, 50.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("筋が風下へ流れる速さ（ワールド単位/秒）。");
        return isChanged;
    }

    // 低空の沙塵の紗幕。風の向きを使うため、wind がある関卡だけで追加できる。
    bool DrawDustVeil(SceneDefinition& definition)
    {
        ImGui::SeparatorText("Dust veil (low air)");
        if (!definition.Wind)
        {
            ImGui::TextDisabled("Dust veil needs a level wind (its flow direction).");
            return false;
        }
        if (!definition.DustVeil)
        {
            if (!ImGui::Button("Add dust veil")) return false;
            definition.DustVeil = DustVeilSettings{};
            definition.DustVeil->Strength = 0.4f;
            return true;
        }
        bool isChanged = ImGui::Checkbox("Enable dust veil", &definition.VisualEffects.IsDustVeilEnabled);
        ImGui::SetItemTooltip("地面近くを風に沿って流れる、薄い砂ぼこりの層を表示します。");
        isChanged |= DrawDustVeilFields(*definition.DustVeil);
        if (ImGui::Button("Remove dust veil"))
        {
            definition.DustVeil.reset();
            isChanged = true;
        }
        return isChanged;
    }

    bool DrawStageVisualEffects(SceneDefinition& definition)
    {
        bool isChanged = false;
        StageVisualEffectsSettings& effects = definition.VisualEffects;
        if (!definition.SkyboxTexture.empty())
        {
            ImGui::SeparatorText("Skybox");
            isChanged |= ImGui::Checkbox("Enable skybox", &effects.IsSkyboxEnabled);
            ImGui::SetItemTooltip("背景に空のテクスチャを表示します。オフにするとステージの背景色が表示されます。");
        }
        if (definition.Wind || definition.DefaultWeather == StageWeather::Sand ||
            std::any_of(definition.StageAreas.begin(), definition.StageAreas.end(),
                [](const StageAreaDefinition& area) { return area.Weather == StageWeather::Sand; }))
        {
            ImGui::SeparatorText("Ground wind");
            isChanged |= ImGui::Checkbox("Enable ground wind particles", &effects.IsWindParticlesEnabled);
            ImGui::SetItemTooltip("プレイヤーの周りで、地面に沿って風に流れる砂の粒子を表示します。");
        }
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
        const bool hasDustSurface = std::any_of(definition.Objects.begin(), definition.Objects.end(),
            [](const SceneObjectDefinition& object) { return object.PlatformAtlas || object.Type == SceneObjectType::StageBuilding; });
        if (hasDustSurface)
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
        std::optional<StageWeather> weather = definition.DefaultWeather;
        if (SelectWeather("Default weather", weather, false))
        {
            definition.DefaultWeather = *weather;
            isChanged = true;
        }
        isChanged |= SelectProfile("Default camera", definition.CameraProfiles, definition.DefaultCameraProfileId, false);
        ImGui::SetItemTooltip("Area の外、またはカメラ profile を指定していない Area で使うカメラ設定。");
        isChanged |= SelectProfile("Default lighting", definition.LightingProfiles, definition.DefaultLightingProfileId, false);
        ImGui::SetItemTooltip("Area の外、または光源 profile を指定していない Area で使う光源と Toon の設定。");
        isChanged |= ImGui::DragFloat("Lighting blend seconds", &definition.LightingBlendSeconds, 0.05f, 0.0f, 30.0f, "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Area が切り替わる時、光源と霧をこの秒数かけて移す。Area ごとに変えられる。0 で即時。");
        isChanged |= ImGui::DragFloat3("Initial camera position", &definition.CameraPosition.x, 0.05f);
        ImGui::SetItemTooltip("ステージ開始時のカメラ位置（ワールド座標）。開始後はゲームのカメラ制御が引き継ぐ。");
        isChanged |= ImGui::DragFloat3("Initial camera target", &definition.CameraTarget.x, 0.05f);
        ImGui::SetItemTooltip("ステージ開始時にカメラが向く注視点（ワールド座標）。");
        isChanged |= ImGui::DragFloat("Near clip", &definition.NearPlane, 0.01f, 0.001f, definition.FarPlane);
        ImGui::SetItemTooltip("カメラからこの距離より近いものは描画しない（ワールド単位）。\n小さすぎると深度の精度が落ち、ちらつきやすくなる。");
        isChanged |= ImGui::DragFloat("Far clip", &definition.FarPlane, 1.0f, definition.NearPlane, 1000000.0f);
        ImGui::SetItemTooltip("カメラからこの距離より遠いものは描画しない（ワールド単位）。");
        isChanged |= DrawDistanceFog(definition);
        isChanged |= DrawDustVeil(definition);
        isChanged |= DrawStageVisualEffects(definition);
        ImGui::SeparatorText("Default movement");
        ImGui::SetItemTooltip("Area の外で使う移動方式。Area 側で上書きできる。");
        isChanged |= DrawMovement(definition.DefaultMovementSettings);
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

    // 選択したオブジェクトの配置・形状・外観と、キャラクター共通設定を編集する。
    void DrawObject(SceneEditor& editor, Game& game)
    {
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
        ImGui::Text("%s (%s)", object.Id.c_str(), ObjectTypeName(object.Type));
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
        const char* parentName = object.ParentId.empty() ? "(World)" : object.ParentId.c_str();
        if (ImGui::BeginCombo("Transform parent", parentName))
        {
            const Transform world = definition.GetObjectWorldTransform(*found);
            if (ImGui::Selectable("(World)", object.ParentId.empty()))
            {
                object.ParentId.clear();
                object.InitialTransform = world;
                isChanged = true;
            }
            for (const SceneObjectDefinition& candidate : definition.Objects)
            {
                if (candidate.Id == id || !Transform::CanParent(candidate.InitialTransform.GetScale())) continue;
                if (ImGui::Selectable(candidate.Id.c_str(), candidate.Id == object.ParentId))
                {
                    object.ParentId = candidate.Id;
                    object.InitialTransform = Transform::RelativeTo(world, definition.GetObjectWorldTransform(candidate));
                    isChanged = true;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SeparatorText("Local Transform");
        isChanged |= ImGui_Transform::Draw(object.InitialTransform, !AllowsFullRotation(object.Type, !object.Heightmap.empty()), object.Type == SceneObjectType::StageCylinder);
        editor.GetPlacementTool().DrawSelectionControls(editor);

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
        if (object.Type == SceneObjectType::StagePlatform)
        {
            isChanged |= ImGui::Checkbox("Collision only", &object.IsCollisionOnly);
            ImGui::SetItemTooltip("当たり判定だけを残し、モデルや影を描かない。F2 で当たり判定を表示できる。");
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
        ImGui::SameLine();
        const bool isOcclusionJump = ImGui::SmallButton("Fade look (all stages)");
        ImGui::SetItemTooltip("Opacity and fade speed are shared by every object. Opens Camera occlusion fade.");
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
        if (isOcclusionJump)
        {
            editor.Select(Kind::CameraOcclusion);
            return;
        }
        if (isOutlineJump)
        {
            s_OutlineFocus = static_cast<int>(object.Type);
            editor.Select(Kind::Rendering);
            return;
        }

        // ----- ゲーム機能 -----
        if (object.Type == SceneObjectType::StagePlatform && !object.IsCollisionOnly)
        {
            ImGui_StageMechanisms::DrawPlatformConversion(editor, object);
        }
        if (object.Type == SceneObjectType::Lucian)
        {
            ImGui::SeparatorText("Gameplay");
            if (ImGui::Button("Open Lucian Editor"))
            {
                ImGui_LucianAnimationEditor::Open();
            }
        }
        if (object.Type == SceneObjectType::EnemyRobot || object.Type == SceneObjectType::EnemyRobotRanged)
        {
            ImGui::SeparatorText("Gameplay");
            if (ImGui::Button("Enemy settings (health, movement, attack)"))
            {
                editor.Select((object.Type == SceneObjectType::EnemyRobot) ? Kind::EnemyMelee : Kind::EnemyRanged);
                return;
            }
            // 演出から敵を指揮できるか確かめる。AI が動いていれば次の判断で上書きされる。
            using ActionState = EnemyRobotBase::ActionState;
            static constexpr std::array<std::pair<ActionState, const char*>, 5> kActions{{
                {ActionState::Idle, "Idle"}, {ActionState::Walk, "Walk"}, {ActionState::Run, "Run"},
                {ActionState::Shoot, "Shoot"}, {ActionState::ElectricAttack, "Electric attack"}}};
            static int s_ActionIndex = 0;
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
            ImGui::Combo("##EnemyAction", &s_ActionIndex, [](void*, int index) { return kActions[index].second; }, nullptr, static_cast<int>(kActions.size()));
            ImGui::SameLine();
            if (ImGui::Button("Start action"))
            {
                const bool isStarted = game.GetEnemies().Command(id, kActions[s_ActionIndex].first);
                editor.SetMessage(isStarted ? "" : "This enemy cannot start that action now.");
            }
            ImGui_Tooltip::Show("EnemyManager 経由でこの敵に行動を始めさせます。遠距離型は Shoot、近接型は Electric attack が攻撃です。");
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
        if (ImGui::BeginCombo("Rail path", preview))
        {
            if (ImGui::Selectable("Straight rail", area.RailPathId.empty()))
            {
                area.RailPathId.clear();
                isChanged = true;
            }
            for (const auto& [id, points] : definition.RailPaths)
            {
                if (ImGui::Selectable(id.c_str(), id == area.RailPathId))
                {
                    area.RailPathId = id;
                    isChanged = true;
                }
            }
            ImGui::EndCombo();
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
        isChanged |= SelectProfile("Camera profile", definition.CameraProfiles, area.CameraProfileId, true);
        isChanged |= SelectProfile("Lighting profile", definition.LightingProfiles, area.LightingProfileId, true);
        bool hasOwnBlend = area.LightingBlendSeconds.has_value();
        if (ImGui::Checkbox("Own lighting blend time", &hasOwnBlend))
        {
            area.LightingBlendSeconds = hasOwnBlend ? std::optional<float>(definition.LightingBlendSeconds) : std::nullopt;
            isChanged = true;
        }
        ImGui::SetItemTooltip("この Area に入る時だけ、光源と霧の漸変秒数を変えます。外すとステージの秒数を使います。");
        if (area.LightingBlendSeconds)
        {
            isChanged |= ImGui::DragFloat("Lighting blend seconds", &*area.LightingBlendSeconds, 0.05f, 0.0f, 30.0f, "%.2f",
                ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("この Area に入った時、光源と霧をこの秒数かけて移す。0 で即時。");
        }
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
        if (ImGui::Button("Edit camera profile"))
        {
            editor.Select(Kind::CameraProfile,
            (area.CameraProfileId.empty()) ? definition.DefaultCameraProfileId : area.CameraProfileId);
        }
        ImGui::SameLine();
        if (ImGui::Button("Edit lighting profile"))
        {
            editor.Select(Kind::LightingProfile,
            (area.LightingProfileId.empty()) ? definition.DefaultLightingProfileId : area.LightingProfileId);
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

    // ----- Inspector：Camera／Lighting profile 頁 -----
    // 光源 profile の霧の上書き。外すと関卡の霧を使う。
    bool DrawFogOverrides(const SceneDefinition& definition, AreaLightingSettings& profile)
    {
        bool isChanged = false;
        ImGui::SeparatorText("Distance fog override");
        if (!definition.DistanceFog)
        {
            ImGui::TextDisabled("Needs a level distanceFog to start from.");
        }
        else
        {
            bool isOverridden = profile.DistanceFog.has_value();
            if (ImGui::Checkbox("Override distance fog", &isOverridden))
            {
                profile.DistanceFog = isOverridden ? definition.DistanceFog : std::nullopt;
                isChanged = true;
            }
            ImGui::SetItemTooltip("この profile を使う Area だけ距離霧を変えます。外すとステージの距離霧を使います。");
            if (profile.DistanceFog)
            {
                isChanged |= DrawDistanceFogFields(*profile.DistanceFog);
                if (definition.Wind)
                {
                    isChanged |= DrawFogDustFields(*profile.DistanceFog);
                }
            }
        }
        ImGui::SeparatorText("Dust veil override");
        if (!definition.Wind)
        {
            ImGui::TextDisabled("Dust veil needs a level wind (its flow direction).");
            return isChanged;
        }
        bool isOverridden = profile.DustVeil.has_value();
        if (ImGui::Checkbox("Override dust veil", &isOverridden))
        {
            profile.DustVeil = isOverridden ? std::optional<DustVeilSettings>(definition.DustVeil.value_or(DustVeilSettings{})) : std::nullopt;
            isChanged = true;
        }
        ImGui::SetItemTooltip("この profile を使う Area だけ紗幕を変えます。室内などで消す時は Veil strength を 0 にします。");
        if (profile.DustVeil)
        {
            isChanged |= DrawDustVeilFields(*profile.DustVeil);
        }
        return isChanged;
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
            if (found == definition.CameraProfiles.end()) return;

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
            if (found == definition.LightingProfiles.end()) return;

            isChanged = ImGui_AreaSettings::DrawLighting(found->second);
            isChanged |= DrawFogOverrides(definition, found->second);
            if (ImGui::Button("Reset lighting settings"))
            {
                found->second = AreaLightingSettings{};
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

    // 関卡の頁は、関卡を開いているときだけ描く。
    void DrawStagePage(SceneEditor& editor, Game& game, Kind kind)
    {
        if (!editor.HasDefinition())
        {
            ImGui::TextDisabled("Open a stage from Scene Contents.");
            return;
        }
        Scope("this stage (saved with the stage file)");
        switch (kind)
        {
        case Kind::Stage: DrawStage(editor); break;
        case Kind::Object: DrawObject(editor, game); break;
        case Kind::Area: DrawArea(editor); break;
        case Kind::CameraProfile: DrawProfile(editor, true); break;
        case Kind::LightingProfile: DrawProfile(editor, false); break;
        case Kind::Mechanism: ImGui_StageMechanisms::DrawRule(editor); break;
        case Kind::Cutscene: ImGui_StageMechanisms::DrawCutscene(editor); break;
        default: break;
        }
    }

    // 剣で敵を倒した一撃の放射ぼかしと鏡頭の揺れ。斬痕と火花は粒子の頁の SwordKillHit で調整する。
    void DrawSwordKillFeedback(SceneEditor& editor)
    {
        ImGui::Spacing();
        std::string message;
        const BarAction action = ImGui_SettingsBar::Draw("SwordKill", "sword kill", SwordKillFeedbackSettingsLoader::kPath, s_IsSwordKillModified);
        if (action == BarAction::Save && SwordKillFeedbackSettingsLoader::Save(SwordKillFeedback::Settings, message))
        {
            s_IsSwordKillModified = false;
        }
        if (action == BarAction::Reload && SwordKillFeedbackSettingsLoader::Load(SwordKillFeedback::Settings, message))
        {
            s_IsSwordKillModified = false;
            message = "Reloaded sword kill settings.";
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
        SwordKillFeedbackSettings& settings = SwordKillFeedback::Settings;
        bool isChanged = false;
        ImGui::SeparatorText("Sword kill (slash and sparks: particle effect SwordKillHit)");
        isChanged |= ImGui::DragFloat("Radial blur time (sec)", &settings.BlurSeconds, 0.01f, 0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Radial blur strength", &settings.BlurStrength, 0.005f, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Swing shake (deg)", &settings.ShakeDegrees, 0.05f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Camera shake along the sword swing as seen on screen.");
        isChanged |= ImGui::DragFloat("Swing shake time (sec)", &settings.ShakeSeconds, 0.01f, 0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Swing shake cycles", &settings.ShakeCycles, 0.1f, 0.0f, 20.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        if (isChanged)
        {
            s_IsSwordKillModified = true;
        }
    }

    // 精密回避の波紋とスロー中の放射ぼかし。スローの長さと速さは主役の設定が持つ。
    void DrawJustEvadeFeedback(SceneEditor& editor)
    {
        ImGui::Spacing();
        std::string message;
        const BarAction action = ImGui_SettingsBar::Draw("JustEvade", "just evade", JustEvadeFeedbackSettingsLoader::kPath, s_IsJustEvadeModified);
        if (action == BarAction::Save && JustEvadeFeedbackSettingsLoader::Save(JustEvadeFeedback::Settings, message))
        {
            s_IsJustEvadeModified = false;
        }
        if (action == BarAction::Reload && JustEvadeFeedbackSettingsLoader::Load(JustEvadeFeedback::Settings, message))
        {
            s_IsJustEvadeModified = false;
            message = "Reloaded just evade settings.";
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
        JustEvadeFeedbackSettings& settings = JustEvadeFeedback::Settings;
        bool isChanged = false;
        ImGui::SeparatorText("Just evade screen");
        isChanged |= ImGui::DragFloat("Slow motion radial blur", &settings.BlurStrength, 0.005f, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Ripple strength", &settings.RippleStrength, 0.001f, 0.0f, 0.2f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Ripple radius", &settings.RippleRadius, 0.01f, 0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Final radius as a ratio of the screen height.");
        isChanged |= ImGui::DragFloat("Ripple time (sec)", &settings.RippleSeconds, 0.01f, 0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        if (isChanged)
        {
            s_IsJustEvadeModified = true;
        }
    }

    // 主役の被弾の反応（画面の乱れ・HUD の揺れ・無敵・倒れた後の停止）。Hit stop の頁の下に別ファイルとして置く。
    void DrawPlayerHitFeedback(SceneEditor& editor)
    {
        ImGui::Spacing();
        std::string message;
        const BarAction action = ImGui_SettingsBar::Draw("PlayerHit", "player hit reaction", PlayerHitFeedbackSettingsLoader::kPath, s_IsPlayerHitModified);
        if (action == BarAction::Save && PlayerHitFeedbackSettingsLoader::Save(PlayerHitFeedback::Settings, message))
        {
            s_IsPlayerHitModified = false;
        }
        if (action == BarAction::Reload && PlayerHitFeedbackSettingsLoader::Load(PlayerHitFeedback::Settings, message))
        {
            s_IsPlayerHitModified = false;
            message = "Reloaded player hit settings.";
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
        PlayerHitFeedbackSettings& settings = PlayerHitFeedback::Settings;
        bool isChanged = false;
        ImGui::SeparatorText("Player hit (medium / heavy)");
        isChanged |= ImGui::DragFloat("Invincible time (sec)", &settings.InvincibleSeconds, 0.01f, 0.0f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Effect time (sec)", &settings.EffectSeconds, 0.01f, 0.05f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Screen glitch and HUD shake length. Match the hit sound (0.7 sec).");
        isChanged |= ImGui::DragFloat("Tear amount", &settings.TearStrength, 0.001f, 0.0f, 0.3f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Color split", &settings.RgbSplit, 0.0005f, 0.0f, 0.05f, "%.4f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("HUD shake (px)", &settings.HudShakePixels, 0.1f, 0.0f, 100.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Light hit HUD shake (px)", &settings.LightHudShakePixels, 0.1f, 0.0f, 100.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SeparatorText("Player defeated");
        isChanged |= ImGui::DragFloat("Freeze time (sec)", &settings.DeathStopSeconds, 0.01f, 0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Dolly zoom FOV scale", &settings.DeathFieldOfViewScale, 0.01f, 0.1f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Field of view at the end of the freeze. The camera pulls back so the player keeps the same size.");
        if (isChanged)
        {
            s_IsPlayerHitModified = true;
        }
    }

    // ----- Inspector：共通設定の頁（Scene Contents の並び順） -----
    void DrawHitStop(SceneEditor& editor)
    {
        std::string message;
        const BarAction action = ImGui_SettingsBar::Draw("HitStop", "all attacks", HitStopSettingsLoader::kPath, s_IsHitStopModified);
        if (action == BarAction::Save && HitStopSettingsLoader::Save(HitStop::Settings, message))
        {
            s_IsHitStopModified = false;
        }
        if (action == BarAction::Reload && HitStopSettingsLoader::Load(HitStop::Settings, message))
        {
            s_IsHitStopModified = false;
            message = "Reloaded hit stop settings.";
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
        HitStopSettings& settings = HitStop::Settings;
        bool isChanged = false;
        ImGui::SeparatorText("Freeze time by hit strength");
        isChanged |= ImGui::DragFloat("Light hit stop time (sec)", &settings.LightHitStopSeconds, 0.005f, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Medium hit stop time (sec)", &settings.MediumHitStopSeconds, 0.005f, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Heavy hit stop time (sec)", &settings.HeavyHitStopSeconds, 0.005f, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat("Enemy kill hit stop time (sec)", &settings.KillHitStopSeconds, 0.005f, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Used when a hit defeats an enemy, if longer than the normal stop.");
        ImGui::SeparatorText("When to stop");
        isChanged |= ImGui::Checkbox("When player hits enemy", &settings.IsEnemyHitEnabled);
        isChanged |= ImGui::Checkbox("When player is hit", &settings.IsPlayerHitEnabled);
        if (isChanged)
        {
            s_IsHitStopModified = true;
        }
        DrawSwordKillFeedback(editor);
        DrawJustEvadeFeedback(editor);
        DrawPlayerHitFeedback(editor);
    }

    // 受撃の揺れ（isShake）か遮蔽の淡化の頁。どちらも gameplay_camera.json に入るので、Save は両方をまとめて書く。
    // 値は即時に反映する。
    void DrawGameplayCamera(SceneEditor& editor, Game& game, bool isShake)
    {
        const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance();
        if (!cameras)
        {
            ImGui::TextDisabled("Camera is unavailable.");
            return;
        }
        GameplayCameraSettings settings = cameras->GetGameplayCameraSettings();
        std::string message;
        const BarAction action = ImGui_SettingsBar::Draw("GameplayCamera", "all stages", "assets/settings/gameplay_camera.json", s_IsGameplayCameraModified);
        if (action == BarAction::Save && GameplayCameraSettingsLoader::Save(settings, message))
        {
            s_IsGameplayCameraModified = false;
        }
        if (action == BarAction::Reload)
        {
            GameplayCameraSettings loaded;
            if (GameplayCameraSettingsLoader::Load(loaded, message))
            {
                cameras->SetGameplayCameraSettings(loaded);
                s_IsGameplayCameraModified = false;
                message = "Reloaded gameplay camera settings.";
            }
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
        ImGui::TextDisabled("%s", game.GetGameplayCameraSettingsMessage().c_str());
        ImGui::TextDisabled("Saves hit shake and occlusion fade together (same file).");
        bool isChanged = false;
        bool isMediumTest = false;
        bool isHeavyTest = false;
        if (isShake)
        {
            ImGui::TextWrapped("Shakes the camera when an attack lands, by hit strength.");
            const auto drawShake = [&isChanged](const char* label, CameraShakeSettings::Profile& profile)
            {
                if (!ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_DefaultOpen)) return false;

                isChanged |= ImGui::DragFloat("Amplitude (deg)", &profile.AmplitudeDegrees, 0.01f, 0.0f, 45.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                isChanged |= ImGui::DragFloat("Duration (sec)", &profile.DurationSeconds, 0.005f, 0.0f, 5.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
                isChanged |= ImGui::DragFloat("Cycles", &profile.Cycles, 0.05f, 0.1f, 20.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                const bool isTest = ImGui::Button("Test");
                ImGui::SetItemTooltip("Plays this shake once on the gameplay camera.");
                ImGui::TreePop();
                return isTest;
            };
            isMediumTest = drawShake("Medium hit", settings.HitShake.Medium);
            isHeavyTest = drawShake("Heavy hit", settings.HitShake.Heavy);
        }
        else
        {
            ImGui::TextWrapped("When an object blocks the view of the player, it turns see-through. "
                "Which objects do this is set per object (Camera interaction on the object page); this page sets how it looks.");
            // CameraOcclusionGroup の順。
            constexpr const char* kGroupLabels[] = {"Ground (heightmap terrain)", "Terrain objects (platform / ramp / cylinder / building)", "Enemies"};
            for (std::size_t index = 0; index < std::size(kGroupLabels); ++index)
            {
                CameraOcclusionSettings::Profile& profile = settings.Occlusion.Groups[index];
                if (!ImGui::TreeNodeEx(kGroupLabels[index], ImGuiTreeNodeFlags_DefaultOpen)) continue;

                isChanged |= ImGui::SliderFloat("Opacity when occluding", &profile.Opacity, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("How see-through a blocking object becomes. 0 is invisible, 1 does not fade.");
                isChanged |= ImGui::DragFloat("Fade rate (/sec)", &profile.FadeRatePerSecond, 0.1f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("How fast it fades out once it blocks the view. Higher is quicker.");
                isChanged |= ImGui::DragFloat("Restore rate (/sec)", &profile.RestoreRatePerSecond, 0.1f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetItemTooltip("How fast it becomes solid again once it no longer blocks the view.");
                ImGui::TreePop();
            }
        }
        if (isChanged)
        {
            cameras->SetGameplayCameraSettings(settings);
            s_IsGameplayCameraModified = true;
        }
        if (isMediumTest || isHeavyTest)
        {
            cameras->RequestShake((isHeavyTest) ? HitStrength::Heavy : HitStrength::Medium);
        }
    }

    bool DrawOutlineNode(const char* label, OutlineSettings& outline, int index)
    {
        const bool isFocused = s_OutlineFocus == index;
        if (isFocused)
        {
            ImGui::SetNextItemOpen(true);
        }
        if (!ImGui::TreeNode(label)) return false;

        if (isFocused)
        {
            ImGui::SetScrollHereY(0.0f);
        }
        const bool isChanged = ImGui_ModelAppearance::DrawOutline(outline);
        ImGui::TreePop();
        return isChanged;
    }

    void DrawRendering(SceneEditor& editor, Game& game)
    {
        const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
        if (!renderer)
        {
            ImGui::TextDisabled("Renderer is unavailable.");
            return;
        }
        std::string message;
        // 陰影、後処理、外輪郭は同じファイル。保存と再読込を一つにまとめる。
        const BarAction action = ImGui_SettingsBar::Draw("Rendering", "all stages", "assets/settings/rendering.json",
            editor.IsRenderingModified() || editor.IsOutlineModified());
        static std::string s_FileMessage;
        if (action == BarAction::Save)
        {
            if (editor.SaveRenderingSettings(game.GetShadowMapPass(), game.GetPostProcessPipeline(), s_FileMessage))
            {
                s_FileMessage = "Saved rendering settings.";
            }
        }
        else if (action == BarAction::Reload)
        {
            if (editor.ReloadRenderingSettings(game, s_FileMessage))
            {
                s_FileMessage = "Reloaded rendering settings.";
            }
        }
        if (!s_FileMessage.empty())
        {
            ImGui::TextWrapped("%s", s_FileMessage.c_str());
        }
        ImGui::SeparatorText("Shadow");
        if (ImGui_ShadowSettings::Draw(game.GetShadowMapPass(), *renderer, message))
        {
            editor.MarkRenderingModified();
        }
        if (ImGui_PostProcessSettings::Draw(game.GetPostProcessPipeline()))
        {
            editor.MarkRenderingModified();
        }
        ImGui::SeparatorText("Outlines");
        ImGui::TextDisabled("One outline per object type; every object of that type shares it.");
        if (!editor.EnsureOutlineSettingsLoaded(message))
        {
            editor.SetMessage(message);
            return;
        }
        ImGui::PushID("Outlines");
        ObjectOutlineSettings outlines = editor.GetOutlineSettings();
        bool isOutlineChanged = false;
        for (int index = 0; index < static_cast<int>(kSceneObjectTypeCount); ++index)
        {
            isOutlineChanged |= DrawOutlineNode(ObjectTypeName(static_cast<SceneObjectType>(index)), outlines.Types[static_cast<std::size_t>(index)], index);
        }
        isOutlineChanged |= DrawOutlineNode("Player sword", outlines.LucianSword, kOutlineSword);
        isOutlineChanged |= DrawOutlineNode("Player drone", outlines.LucianDrone, kOutlineDrone);
        ImGui::PopID();
        // 外輪郭を開いて見せるのは、この頁が実際に描かれたときだけ。
        s_OutlineFocus = -1;
        if (isOutlineChanged)
        {
            editor.SetOutlineSettings(outlines);
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
    }

    void DrawFootprintTextures(const FootprintMap& map)
    {
        ImGui::SeparatorText("Footprint textures");
        const unsigned int updateCount = map.GetDebugUpdateCount();
        if (updateCount == 0)
        {
            ImGui::TextDisabled("Open a sand stage to see the footprint textures.");
            return;
        }

        const int current = map.GetDebugCurrentIndex();
        const int previous = 1 - current;
        constexpr char kTextureNames[] = "AB";
        const float availableWidth = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x;
        const float width = std::clamp(availableWidth * 0.5f - 2.0f, 1.0f, 256.0f);
        constexpr ImVec4 kActiveBorder(1.0f, 0.25f, 1.0f, 1.0f);
        constexpr ImVec4 kInactiveBorder(0.55f, 0.55f, 0.55f, 1.0f);
        for (int index = 0; index < 2; ++index)
        {
            if (index != 0)
            {
                ImGui::SameLine();
            }
            ImGui::BeginGroup();
            const bool isLatest = index == current;
            ImGui::Text("%c  %s", kTextureNames[index], isLatest ? "Latest" : "Previous");
            ID3D11ShaderResourceView* texture = map.GetDebugTexture(index);
            if (texture)
            {
                const ImVec4& border = isLatest ? kActiveBorder : kInactiveBorder;
                ImGui::Image(texture, {width, width}, {0.0f, 0.0f}, {1.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}, border);
            }
            ImGui::EndGroup();
        }
        if (updateCount > 1)
        {
            ImGui::Text("Update %u: %c -> %c", updateCount - 1, kTextureNames[current], kTextureNames[previous]);
        }
        ImGui::Text("Update %u: %c -> %c", updateCount, kTextureNames[previous], kTextureNames[current]);
        ImGui::TextDisabled("Red: dents   Green: rims");
    }

    // 足跡の凹みの見た目。全ステージ共通で assets/settings/footprints.json に保存する。
    void DrawFootprints(SceneEditor& editor, Game& game)
    {
        std::string message;
        const BarAction action = ImGui_SettingsBar::Draw("Footprints", "all stages", "assets/settings/footprints.json", s_IsFootprintsModified);
        if (action == BarAction::Save && FootprintSettingsLoader::SaveLook(game.GetFootprintSettings(), message))
        {
            s_IsFootprintsModified = false;
        }
        if (action == BarAction::Reload)
        {
            FootprintSettings reloaded;
            if (FootprintSettingsLoader::Load(reloaded, message))
            {
                game.SetFootprintSettings(reloaded);
                s_IsFootprintsModified = false;
                message = "Reloaded footprint settings.";
            }
        }
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
        FootprintSettings settings = game.GetFootprintSettings();
        if (!settings.IsEnabled)
        {
            ImGui::TextWrapped("footprints.json failed to load, so footprints are off. Fix the file and press Reload.");
            return;
        }
        ImGui::TextWrapped("Whether a stage shows footprints is set per stage (Stage settings > Sand terrain).");
        ImGui::SeparatorText("Strength");
        bool isChanged = false;
        // 範囲は FootprintSettingsLoader の検証と同じ。
        isChanged |= ImGui::SliderFloat("Dent depth", &settings.Depth, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("凹みの深さ。大きいほど陰影が濃くなります。上げすぎると斜めから見た時に段の模様が出ます。");
        isChanged |= ImGui::SliderFloat("Rim height", &settings.RimHeight, 0.0f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("凹みの周りの盛り上がりの高さ。");
        isChanged |= ImGui::SliderFloat("Dent darken", &settings.Darken, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("凹みの底を暗くする割合。0 は暗くしない。");
        for (const auto& [label, step] : {std::pair{"Player size", &settings.Player}, std::pair{"Enemy size", &settings.Enemy}})
        {
            ImGui::SeparatorText(label);
            ImGui::PushID(label);
            isChanged |= ImGui::SliderFloat("Step radius", &step->Radius, 0.02f, 2.0f, "%.2f",
                ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
            ImGui::SetItemTooltip("歩きの足跡の半径。");
            isChanged |= ImGui::SliderFloat("Slide radius", &step->SlideRadius, 0.02f, 2.0f, "%.2f",
                ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic);
            ImGui::SetItemTooltip("衝刺やノックバックで残る溝の半径。");
            isChanged |= ImGui::SliderFloat("Landing scale", &step->LandingScale, 0.0f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("着地の足跡は Step radius のこの倍率。0 は残さない。");
            ImGui::PopID();
        }
        if (isChanged)
        {
            game.SetFootprintSettings(settings);
            s_IsFootprintsModified = true;
        }
        DrawFootprintTextures(game.GetFootprintMap());
    }

    bool DrawDisplayChoice(const char* label, const char* current, int& value, int maximum)
    {
        ImGui::PushID(label);
        ImGui::TextUnformatted(label);
        ImGui::SameLine();
        ImGui::BeginDisabled(value <= 0);
        const bool isPreviousPressed = ImGui::ArrowButton("previous", ImGuiDir_Left);
        const bool isPreviousFocused = ImGui::IsItemFocused();
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextUnformatted(current);
        ImGui::SameLine();
        ImGui::BeginDisabled(value >= maximum);
        const bool isNextPressed = ImGui::ArrowButton("next", ImGuiDir_Right);
        const bool isNextFocused = ImGui::IsItemFocused();
        ImGui::EndDisabled();
        const bool isFocused = isPreviousFocused || isNextFocused;
        const bool isLeft = isPreviousPressed || (isFocused && ImGui::IsKeyPressed(ImGuiKey_LeftArrow));
        const bool isRight = isNextPressed || (isFocused && ImGui::IsKeyPressed(ImGuiKey_RightArrow));
        ImGui::PopID();
        if (isLeft && value > 0)
        {
            --value;
            return true;
        }
        if (isRight && value < maximum)
        {
            ++value;
            return true;
        }
        return false;
    }

    // この PC の表示設定。遊戯の一時停止メニューと同じ値で、変えるとすぐ反映・保存される。
    void DrawLocalDisplay(Game& game)
    {
        Scope("this PC only (config/player_preferences.json, applied and saved immediately)");
        ImGui::TextDisabled("Same settings as the pause menu. Not part of the game data.");
        PlayerPreferencesController& preferences = game.GetPreferences();
        PlayerPreferencesData display = preferences.GetCurrent();
        const char* modes[] = {"Windowed", "Borderless"};
        bool isDisplayChanged = DrawDisplayChoice("Window mode", modes[display.WindowMode], display.WindowMode, 1);
        char resolutionLabel[16]{};
        std::snprintf(resolutionLabel, sizeof(resolutionLabel), "%dp", PlayerPreferences::kResolutionHeights[display.Resolution]);
        isDisplayChanged |= DrawDisplayChoice("Resolution", resolutionLabel, display.Resolution, preferences.GetMaxResolution());
        if (isDisplayChanged)
        {
            preferences.RequestDisplaySettings(display);
        }
        if (!preferences.GetDisplaySettingsMessage().empty())
        {
            ImGui::TextWrapped("%s", preferences.GetDisplaySettingsMessage().c_str());
        }
        int frameLimit = display.FrameLimit;
        const char* frameLimits[] = {"30 FPS", "60 FPS", "Unlimited"};
        if (DrawDisplayChoice("Frame rate limit", frameLimits[frameLimit], frameLimit, 2))
        {
            preferences.SetFrameLimit(frameLimit);
        }
    }

}

// ===== 毎フレーム =====

void ImGui_SceneEditor::Draw(SceneEditor& editor, Game& game, bool isVisible)
{
    std::uint64_t characterId = 0;
    if (isVisible)
    {
        bool& isContents = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Stage);
        if (isContents)
        {
            if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Stage), &isContents))
            {
                DrawContents(editor, game);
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
            if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Inspector), &isInspector))
            {
                ImGui::PushItemWidth(-150.0f);
                // 共通設定の頁は関卡を開いていなくても使える。
                const Kind kind = editor.GetSelection().Type;
                switch (kind)
                {
                case Kind::EnemyMelee: ImGui_CombatSettings::DrawEnemyMelee(editor); break;
                case Kind::EnemyRanged: ImGui_CombatSettings::DrawEnemyRanged(editor); break;
                case Kind::EnemyAnimations: ImGui_CombatSettings::DrawEnemyAnimations(editor); break;
                case Kind::Bullets: ImGui_CombatSettings::DrawBullets(editor); break;
                case Kind::HitStop: DrawHitStop(editor); break;
                case Kind::HitCameraShake: DrawGameplayCamera(editor, game, true); break;
                case Kind::CameraOcclusion: DrawGameplayCamera(editor, game, false); break;
                case Kind::Rendering: DrawRendering(editor, game); break;
                case Kind::Particles:
                {
                    const std::shared_ptr<PlayableCharacterBase> player = game.GetSceneDefinitionApplier().GetPlayer();
                    ImGui_ParticleEffects::Draw(editor, player.get());
                    break;
                }
                case Kind::Footprints: DrawFootprints(editor, game); break;
                case Kind::LocalDisplay: DrawLocalDisplay(game); break;
                default: DrawStagePage(editor, game, kind); break;
                }
                if (!editor.GetMessage().empty())
                {
                    ImGui::Separator();
                    ImGui::TextWrapped("%s", editor.GetMessage().c_str());
                }
                ImGui::PopItemWidth();
            }
            ImGui::End();
        }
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

void ImGui_SceneEditor::FocusOutline(SceneEditor& editor, SceneObjectType type)
{
    s_OutlineFocus = static_cast<int>(type);
    editor.Select(Kind::Rendering);
    s_IsInspectorFocusRequested = true;
}
