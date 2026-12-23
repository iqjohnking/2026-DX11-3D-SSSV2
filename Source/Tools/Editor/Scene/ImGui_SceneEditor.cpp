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

#include "Core/Game.h"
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
        std::string Path = "assets/stage/new_stage.json";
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
                static SceneObjectType s_NewType = SceneObjectType::StageGround;
                if (ImGui::BeginCombo("New type", ObjectTypeName(s_NewType)))
                {
                    for (SceneObjectType type : ImGui_SceneEditor::kObjectTypeOrder)
                    {
                        // 主役は一人だけなので追加できない。
                        if (type == SceneObjectType::Lucian) continue;
                        if (ImGui::Selectable(ObjectTypeName(type), type == s_NewType))
                        {
                            s_NewType = type;
                        }
                    }
                    ImGui::EndCombo();
                }
                static int s_BuildingIndex = 1;
                if (s_NewType == SceneObjectType::StageBuilding) ImGui::SliderInt("Building model", &s_BuildingIndex, 1, StageBuilding::kModelCount);
                if (ImGui::Button("Add object"))
                {
                    std::string error;
                    editor.AddObject(s_NewType, error, s_BuildingIndex);
                    editor.SetMessage(error);
                }
                ImGui::SameLine();
                ImGui::BeginDisabled(!editor.IsEnabled());
                if (ImGui::Button("Place with mouse"))
                {
                    editor.GetPlacementTool().BeginPlacement(s_NewType, s_BuildingIndex);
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
        // 関卡をまたいで共用する設定は Game Settings の窓にある。ここはその窓を開くだけ。
        if (ImGui::Selectable("Shared game settings -> Game Settings"))
        {
            ImGui_GameSettings::Open();
        }
        ImGui::SetItemTooltip("Enemies, bullets, hit stop, camera, rendering, particles, footprints and local display (all stages).");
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
                    "name default camera lighting clip near far movement rail weather wind rain snow sand distance height fog dust noise particle sky ground environment");
                const SceneDefinition& definition = editor.GetDefinition();
                DrawSceneLayout(editor, definition);
                DrawStageProfiles(editor, definition);
            }
        }
    }

    // ----- Inspector：Stage 頁 -----
    // 距離霧の数値。関卡と光源 profile の上書きで共用する。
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

    // 距離霧の色はステージの背景色を使う。
    bool DrawDistanceFog(SceneDefinition& definition)
    {
        ImGui::SeparatorText("Distance Fog");
        ImGui_Tooltip::Show("遠くの地形や建物を背景色になじませます。高さや風の影響は受けません。");
        if (!definition.Fog.Distance)
        {
            ImGui::TextDisabled("No fog.distance in this stage file (it also needs backgroundColor).");
            return false;
        }
        DistanceFogSettings& fog = *definition.Fog.Distance;
        bool isChanged = ImGui::Checkbox("Enable distance fog", &definition.VisualEffects.IsDistanceFogEnabled);
        ImGui_Tooltip::Show("距離霧だけを切り替えます。オフにしても Height Fog と砂粒は残ります。");
        isChanged |= DrawDistanceFogFields(fog);
        return isChanged;
    }

    // ステージと Area の両方で同じ項目を編集する。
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

    bool DrawDustNoise(SceneDefinition& definition)
    {
        ImGui::SeparatorText("Dust Noise");
        ImGui_Tooltip::Show("砂嵐のときに地形や建物の前を流れる砂の模様です。流れる速さは Stage Wind の Dust noise influence で調整します。");
        if (!definition.Fog.DustNoise)
        {
            const bool isAdded = ImGui::Button("Add dust noise");
            ImGui_Tooltip::Show("砂の模様を追加します。色を選び、Noise strength を上げてください。");
            if (!isAdded) return false;
            definition.Fog.DustNoise = DustNoiseSettings{};
            return true;
        }
        bool isChanged = ImGui::Checkbox("Enable dust noise", &definition.VisualEffects.IsDustNoiseEnabled);
        ImGui_Tooltip::Show("流れる砂の模様だけを切り替えます。距離霧、高度フォグ、砂粒には影響しません。");
        isChanged |= DrawDustNoiseFields(*definition.Fog.DustNoise);
        if (ImGui::Button("Remove dust noise"))
        {
            definition.Fog.DustNoise.reset();
            isChanged = true;
        }
        ImGui_Tooltip::Show("ステージの模様の設定を削除します。一時的に隠すには Enable dust noise をオフにします。");
        return isChanged;
    }

    bool DrawHeightFog(SceneDefinition& definition)
    {
        ImGui::SeparatorText("Height Fog");
        ImGui_Tooltip::Show("天気に関係なく地表付近や空にかかる霧です。高さによって濃さが変わります。");
        if (!definition.Fog.HeightFog)
        {
            const bool isAdded = ImGui::Button("Add height fog");
            ImGui_Tooltip::Show("高度フォグの設定を追加します。色を選び、Density と Max opacity を 0 より大きくすると表示されます。");
            if (!isAdded) return false;
            definition.Fog.HeightFog = HeightFogSettings{};
            return true;
        }
        bool isChanged = ImGui::Checkbox("Enable height fog", &definition.VisualEffects.IsHeightFogEnabled);
        ImGui_Tooltip::Show("高度フォグだけを切り替えます。設定を残したまま見た目を比較できます。");
        isChanged |= DrawHeightFogFields(*definition.Fog.HeightFog);
        if (ImGui::Button("Remove height fog"))
        {
            definition.Fog.HeightFog.reset();
            isChanged = true;
        }
        ImGui_Tooltip::Show("ステージの高度フォグの設定を削除します。一時的に隠すだけなら Enable height fog をオフにします。");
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
        isChanged |= SelectProfile("Default camera", definition.CameraProfiles, definition.DefaultCameraProfileId, false);
        ImGui::SetItemTooltip("Area の外、またはカメラ profile を指定していない Area で使うカメラ設定。");
        isChanged |= SelectProfile("Default lighting", definition.LightingProfiles, definition.DefaultLightingProfileId, false);
        ImGui::SetItemTooltip("Area の外、または光源 profile を指定していない Area で使う光源と Toon の設定。");
        isChanged |= ImGui::DragFloat("Lighting blend seconds", &definition.LightingBlendSeconds, 0.05f, 0.0f, 30.0f, "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("Area が切り替わる時、光源と霧をこの秒数かけて移す。Area ごとに変えられる。0 で即時。");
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
        isChanged |= DrawDistanceFog(definition);
        isChanged |= DrawHeightFog(definition);
        if (definition.DefaultWeather == StageWeather::Sand)
        {
            isChanged |= DrawDustNoise(definition);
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
            ImGui_GameSettings::Open(ImGui_GameSettings::Page::CameraOcclusion);
            return;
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
            ImGui::SeparatorText("Gameplay");
            if (ImGui::Button("Player settings"))
            {
                ImGui_GameSettings::Open(ImGui_GameSettings::Page::LucianFootsteps);
            }
            ImGui::SetItemTooltip("Opens Settings > Player (footsteps, appearance, sword trail, secondary motion).");
            ImGui::SameLine();
            if (ImGui::Button("Action Editor"))
            {
                ImGui_LucianAnimationEditor::Open();
            }
            ImGui::SetItemTooltip("Opens the Action Editor (actions, animations, blends).");
        }
        if (object.Type == SceneObjectType::EnemyRobotFlying || object.Type == SceneObjectType::EnemyRobotBoss)
        {
            ImGui::SeparatorText("Gameplay");
            if (ImGui::Button("Enemy settings (health, movement, attack)"))
            {
                ImGui_GameSettings::Open((object.Type == SceneObjectType::EnemyRobotFlying) ? ImGui_GameSettings::Page::EnemyFlying : ImGui_GameSettings::Page::EnemyBoss);
                return;
            }
        }
        if (object.Type == SceneObjectType::EnemyRobot || object.Type == SceneObjectType::EnemyRobotRanged)
        {
            ImGui::SeparatorText("Gameplay");
            if (ImGui::Button("Enemy settings (health, movement, attack)"))
            {
                ImGui_GameSettings::Open((object.Type == SceneObjectType::EnemyRobot) ? ImGui_GameSettings::Page::EnemyMelee : ImGui_GameSettings::Page::EnemyRanged);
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
        ImGui_Tooltip::Show("このエリアの天気です。Use stage default でステージの天気を使います。None でも高度フォグは残ります。");
        isChanged |= SelectProfile("Camera profile", definition.CameraProfiles, area.CameraProfileId, true);
        const bool isCameraJump = ImGui::Button("Edit camera profile");
        ImGui::SetItemTooltip("Opens Settings > Camera > Area cameras (this stage) with this area's camera selected.");
        isChanged |= SelectProfile("Lighting profile", definition.LightingProfiles, area.LightingProfileId, true);
        const bool isLightingJump = ImGui::Button("Edit lighting profile");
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
        // 移動先の頁は選択対象を変えるため、この頁の変更を反映してから開く。
        if (isCameraJump)
        {
            ImGui_GameSettings::FocusAreaCamera((area.CameraProfileId.empty()) ? definition.DefaultCameraProfileId : area.CameraProfileId);
        }
        if (isLightingJump)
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
        ImGui::SeparatorText("Distance Fog override");
        ImGui_Tooltip::Show("この光源設定を使うエリアの距離霧を調整します。");
        if (!definition.Fog.Distance)
        {
            ImGui::TextDisabled("Needs a level fog.distance to start from.");
        }
        else
        {
            bool isOverridden = profile.Fog.Distance.has_value();
            if (ImGui::Checkbox("Override distance fog", &isOverridden))
            {
                profile.Fog.Distance = isOverridden ? definition.Fog.Distance : std::nullopt;
                isChanged = true;
            }
            ImGui::SetItemTooltip("この profile を使う Area だけ距離霧を変えます。外すとステージの距離霧を使います。");
            if (profile.Fog.Distance)
            {
                isChanged |= DrawDistanceFogFields(*profile.Fog.Distance);
            }
        }
        ImGui::SeparatorText("Height Fog override");
        ImGui_Tooltip::Show("この光源設定を使うエリアの高度フォグを調整します。");
        bool isHeightOverridden = profile.Fog.HeightFog.has_value();
        if (ImGui::Checkbox("Override height fog", &isHeightOverridden))
        {
            if (isHeightOverridden)
            {
                profile.Fog.HeightFog = definition.Fog.HeightFog.value_or(HeightFogSettings{});
            }
            else
            {
                profile.Fog.HeightFog.reset();
            }
            isChanged = true;
        }
        ImGui_Tooltip::Show("高度フォグだけを上書きします。オフにするとステージの設定に戻ります。");
        if (profile.Fog.HeightFog)
        {
            isChanged |= DrawHeightFogFields(*profile.Fog.HeightFog);
        }

        ImGui::SeparatorText("Dust Noise override");
        ImGui_Tooltip::Show("この光源設定を使うエリアの砂の模様を調整します。");
        bool isNoiseOverridden = profile.Fog.DustNoise.has_value();
        if (ImGui::Checkbox("Override dust noise", &isNoiseOverridden))
        {
            if (isNoiseOverridden)
            {
                profile.Fog.DustNoise = definition.Fog.DustNoise.value_or(DustNoiseSettings{});
            }
            else
            {
                profile.Fog.DustNoise.reset();
            }
            isChanged = true;
        }
        ImGui_Tooltip::Show("砂の模様だけを上書きします。このエリアだけで消すには Noise strength を 0 にします。");
        if (profile.Fog.DustNoise)
        {
            isChanged |= DrawDustNoiseFields(*profile.Fog.DustNoise);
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
        ImGui_SettingsBar::DrawInfo(editor.GetSourcePath().empty() ? "New stage (use Save as in Scene Contents)" : editor.GetSourcePath().c_str(),
            "This stage", "Live. Save in Scene Contents writes the stage file.");
        ImGui::Separator();
        switch (kind)
        {
        case Kind::Stage: DrawStage(editor); break;
        case Kind::Object: DrawObject(editor, game); break;
        case Kind::Area: DrawArea(editor); break;
        case Kind::CameraProfile: DrawProfile(editor, true); break;
        case Kind::LightingProfile: DrawProfile(editor, false); break;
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
        ImGui_StageMechanisms::DrawCutsceneEditor(editor);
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
