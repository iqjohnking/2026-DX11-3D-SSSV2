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
#include "Core/HitStop.h"
#include "Core/HitStopSettingsLoader.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Settings/RenderingSettingsLoader.h"

#include "Object/Character/Lucian/LucianCharacter.h"
#include "Object/Character/Lucian/Data/LucianDataLoader.h"

#include "File/AssetPath.h"
#include "Resource/ResourceManager.h"

#include "Tools/Editor/Character/ImGui_CombatSettings.h"
#include "Tools/Editor/Character/ImGui_LucianAnimationEditor.h"
#include "Tools/Editor/Character/ImGui_LucianSettings.h"
#include "Tools/Editor/Rendering/ImGui_LucianRenderingSettings.h"
#include "Tools/Editor/Rendering/ImGui_ModelAppearance.h"
#include "Tools/Editor/Rendering/ImGui_ParticleEffects.h"
#include "Tools/Editor/Rendering/ImGui_PostProcessSettings.h"
#include "Tools/Editor/Rendering/ImGui_ShadowSettings.h"
#include "Tools/Editor/Scene/ImGui_AreaSettings.h"
#include "Tools/Editor/Scene/ImGui_Transform.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_SettingsBar.h"
#include "Tools/ImGui_ToolLayout.h"

using namespace DirectX::SimpleMath;

namespace
{
    using Kind = EditorSelection::Kind;
    enum class FileAction { None, New, Load, SaveAs };
    struct FileControls
    {
        std::string Path = "assets/stage/desert.json";
        std::string Source;
        std::string PendingPath;
        FileAction Pending = FileAction::None;
    };
    FileControls s_Files;
    ImGuiTextFilter s_Filter;
    LucianCharacterData s_LucianCombat;
    bool s_IsLucianCombatLoaded = false;
    bool s_IsLucianCombatModified = false;
    std::string s_LucianCombatMessage;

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
        case SceneObjectType::StageRamp: return "Ramp";
        case SceneObjectType::StageCylinder: return "Cylinder";
        case SceneObjectType::Lucian: return "Player";
        case SceneObjectType::EnemyRobot: return "Enemy Robot (Melee)";
        case SceneObjectType::EnemyRobotRanged: return "Enemy Robot (Ranged)";
        case SceneObjectType::Goal: return "Goal";
        case SceneObjectType::StageBuilding: return "Building";
        }
        return "Unknown";
    }

    void ExecuteFileAction(SceneEditor& editor)
    {
        std::string message;
        const FileAction action = s_Files.Pending;
        s_Files.Pending = FileAction::None;
        if (action == FileAction::New)
        {
            editor.NewStage();
            s_Files.Path = "assets/stage/new_stage.json";
        }
        if (action == FileAction::Load)
        {
            if (editor.Load(s_Files.PendingPath, message))
            {
                message = "Loaded stage; rebuilding the world.";
            }
            editor.SetMessage(message);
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
        bool isConfirm = editor.IsModified() && (action == FileAction::New || action == FileAction::Load);
        if (action == FileAction::SaveAs && s_Files.PendingPath != editor.GetSourcePath())
        {
            std::string resolved, message;
            if (!AssetPath::Resolve(s_Files.PendingPath, resolved, message))
            {
                editor.SetMessage(message);
                s_Files.Pending = FileAction::None;
                return;
            }
            std::error_code error;
            isConfirm = std::filesystem::exists(std::filesystem::path(std::u8string(resolved.begin(), resolved.end())), error);
            if (error)
            {
                editor.SetMessage(error.message());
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
        EditText("JSON path", s_Files.Path);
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
        ImGui::TextUnformatted((editor.IsModified()) ? "Unsaved stage changes" : "Stage saved");
        ImGui::TextWrapped("Changes appear immediately. Save keeps only this stage file; each shared settings page has its own Save.");
        if (!editor.GetMessage().empty())
        {
            ImGui::TextWrapped("%s", editor.GetMessage().c_str());
        }
    }

    // keywords は検索だけに使う語。頁の中の項目名でも、その頁を探せるようにする。
    // 一覧の項目を二度押したとき、Inspector を開いて前に出す要求。Inspector を描く前に受け取る。
    bool s_IsInspectorFocusRequested = false;

    void RequestInspectorOnDoubleClick()
    {
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
        {
            s_IsInspectorFocusRequested = true;
        }
    }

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

    // 開閉できる一覧項目。名前を押すと選択、三角で中身を開閉する。true のときは呼び出し側が TreePop する。
    bool TreeItem(SceneEditor& editor, Kind kind, const char* label, const char* keywords)
    {
        if (!s_Filter.PassFilter(label) && !s_Filter.PassFilter(keywords)) return false;

        const EditorSelection& selected = editor.GetSelection();
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
        if (selected.Type == kind && selected.Id.empty())
        {
            flags |= ImGuiTreeNodeFlags_Selected;
        }
        ImGui::PushID(static_cast<int>(kind));
        const bool isOpen = ImGui::TreeNodeEx(label, flags);
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
        {
            editor.Select(kind, {});
        }
        RequestInspectorOnDoubleClick();
        ImGui::PopID();
        return isOpen;
    }

    using BarAction = ImGui_SettingsBar::Action;
    // Rendering 頁で開いて見せる外輪郭の種類。Types の添字、剣とドローンはその後ろ。無指定は -1。
    constexpr int kOutlineSword = static_cast<int>(kSceneObjectTypeCount);
    constexpr int kOutlineDrone = kOutlineSword + 1;
    int s_OutlineFocus = -1;

    // 頁の対象範囲。物件、関卡、共通のどれを変えているかを頁の先頭で示す。
    void Scope(const char* text)
    {
        ImGui::TextDisabled("Scope: %s", text);
    }

    // 遊戯カメラの共通設定は CameraManager が現在値を持つ。ここは未保存かどうかだけを覚える。
    bool s_IsGameplayCameraModified = false;
    bool s_IsHitStopModified = false;
    // Combat feel から跳んだフレームだけ、Lucian 頁の Just Evade を開いて見せる。
    bool s_IsJustEvadeFocusRequested = false;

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
        PlayerPreferencesData display = game.GetPlayerPreferences();
        const char* modes[] = {"Windowed", "Borderless"};
        bool isDisplayChanged = DrawDisplayChoice("Window mode", modes[display.WindowMode], display.WindowMode, 1);
        char resolutionLabel[16]{};
        std::snprintf(resolutionLabel, sizeof(resolutionLabel), "%dp", PlayerPreferences::kResolutionHeights[display.Resolution]);
        isDisplayChanged |= DrawDisplayChoice("Resolution", resolutionLabel, display.Resolution, game.GetMaxResolution());
        if (isDisplayChanged)
        {
            game.RequestDisplaySettings(display);
        }
        if (!game.GetDisplaySettingsMessage().empty())
        {
            ImGui::TextWrapped("%s", game.GetDisplaySettingsMessage().c_str());
        }
        int frameLimit = game.GetFrameLimit();
        const char* frameLimits[] = {"30 FPS", "60 FPS", "Unlimited"};
        if (DrawDisplayChoice("Frame rate limit", frameLimits[frameLimit], frameLimit, 2))
        {
            game.SetFrameLimit(frameLimit);
        }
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
        if (action == BarAction::Save && editor.SaveRenderingSettings(game.GetShadowMapPass(), game.GetPostProcessPipeline(), message) &&
            editor.SaveOutlineSettings(message))
        {
            message = "Saved rendering settings.";
        }
        if (action == BarAction::Reload && editor.ReloadRenderingSettings(game, message) && editor.ReloadOutlineSettings(message))
        {
            message = "Reloaded rendering settings.";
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

    // 検索付きの配置一覧を描き、Inspector の選択対象を切り替える。
    void DrawContents(SceneEditor& editor)
    {
        s_Filter.Draw("Search", -1.0f);
        ImGui::SetItemTooltip("Filters by name and by the settings each page contains (e.g. shadow, outline, drone).");
        // 関卡ファイルに保存するもの。
        if (ImGui::CollapsingHeader((editor.IsModified()) ? "This stage *###ThisStage" : "This stage###ThisStage", ImGuiTreeNodeFlags_DefaultOpen))
        {
            DrawFiles(editor);
            if (editor.HasDefinition())
            {
                Item(editor, Kind::Stage, {}, "Stage settings",
                    "name default camera lighting clip near far movement rail fog dust veil sky ground environment");
                const SceneDefinition& definition = editor.GetDefinition();
                // 新しい物件・区域を足す道具は、それぞれの一覧の先頭に置く。
                if (ImGui::TreeNodeEx("Objects", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    static int s_ObjectType = 0;
                    ImGui::Combo("New type", &s_ObjectType, "Ground\0Platform\0Ramp\0Cylinder\0Enemy Robot (Melee)\0Enemy Robot (Ranged)\0Goal\0Building\0");
                    static int s_BuildingIndex = 1;
                    if (s_ObjectType == 7) ImGui::SliderInt("Building model", &s_BuildingIndex, 1, kStageBuildingModelCount);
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
                    ImGui::SetItemTooltip("F1 must be on. Grid and snap are in the Placement section of the Inspector.");
                    for (const SceneObjectDefinition& object : definition.Objects)
                    {
                        Item(editor, Kind::Object, object.Id, object.Id + " (" + ObjectTypeName(object.Type) + ")" + ((object.IsActive) ? "" : " [inactive]"));
                    }
                    ImGui::TreePop();
                }
                if (ImGui::TreeNodeEx("Areas", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    if (ImGui::Button("Add area"))
                    {
                        editor.AddArea();
                    }
                    for (const StageAreaDefinition& area : definition.StageAreas)
                    {
                        Item(editor, Kind::Area, area.Id, area.Id);
                    }
                    ImGui::TreePop();
                }
                if (ImGui::TreeNodeEx("Stage camera profiles###CameraProfiles", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    for (const auto& [id, settings] : definition.CameraProfiles) { (void)settings; Item(editor, Kind::CameraProfile, id, id, "camera fov yaw pitch arm orbit look ahead"); }
                    ImGui::TreePop();
                }
                if (ImGui::TreeNodeEx("Stage lighting profiles###LightingProfiles", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    for (const auto& [id, settings] : definition.LightingProfiles) { (void)settings; Item(editor, Kind::LightingProfile, id, id, "light ambient diffuse direction toon shadow color"); }
                    ImGui::TreePop();
                }
            }
        }
        // 関卡をまたいで共用する設定。それぞれの頁の Save で、その設定ファイルへ保存する。
        if (ImGui::CollapsingHeader("Shared settings (all stages)", ImGuiTreeNodeFlags_DefaultOpen))
        {
            // Lucian の設定はすべて Lucian Editor にある。ここは選択状態を持たず、その窓を開くだけ。
            if (s_Filter.PassFilter("Player (Lucian)") || s_Filter.PassFilter(
                "lucian player face sdf shadow dither fade drone projectile camera actions animations transitions blends afterimage body skirt cloth ear spring lock target framing evade foot ik"))
            {
                const bool isLucianModified = editor.IsLucianModified() || editor.IsDroneProjectileCameraModified() || editor.IsAnimationModified() ||
                    editor.GetCharacterSettingsEditor().IsActionSettingsModified || editor.GetCharacterSettingsEditor().IsAnimationDefinitionsModified ||
                    ImGui_LucianSettings::IsBodyModified() || ImGui_LucianSettings::IsAfterimageModified() || s_IsLucianCombatModified;
                if (ImGui::Selectable(isLucianModified ? "Player (Lucian) *###PlayerLucian" : "Player (Lucian)###PlayerLucian"))
                {
                    ImGui_LucianAnimationEditor::Open();
                }
                ImGui::SetItemTooltip("Opens the Lucian Editor window (combat, appearance, actions, animations, body).");
            }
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
            if (ImGui::TreeNodeEx("Combat feel", ImGuiTreeNodeFlags_DefaultOpen))
            {
                Item(editor, Kind::HitStop, {}, "Hit stop", "hit stop freeze impact light medium heavy time player enemy", s_IsHitStopModified);
                Item(editor, Kind::HitCameraShake, {}, "Hit camera shake", "camera hit shake amplitude duration cycles medium heavy",
                    s_IsGameplayCameraModified);
                // 値は Lucian の頁にあるので、ここは選択状態を持たない跳び先だけ。
                if (s_Filter.PassFilter("Just evade slow motion -> Lucian Editor time scale"))
                {
                    if (ImGui::Selectable("Just evade slow motion -> Lucian Editor"))
                    {
                        ImGui_LucianAnimationEditor::Open(ImGui_LucianAnimationEditor::Tab::Combat);
                        s_IsJustEvadeFocusRequested = true;
                    }
                    ImGui::SetItemTooltip("Slow motion after a successful just evade. Saved in lucian.json; opens Just Evade on the Combat tab of the Lucian Editor.");
                }
                ImGui::TreePop();
            }
            Item(editor, Kind::CameraOcclusion, {}, "Camera occlusion fade",
                "camera occlusion fade opacity transparent wall block see through", s_IsGameplayCameraModified);
            if (ImGui::TreeNodeEx("Rendering & effects", ImGuiTreeNodeFlags_DefaultOpen))
            {
                Item(editor, Kind::Rendering, {}, "Rendering",
                    "rendering shadow csm bloom tone mapping exposure color grading contrast saturation fxaa outline",
                    editor.IsRenderingModified() || editor.IsOutlineModified());
                Item(editor, Kind::Particles, {}, "Particle effects",
                    "particle effect vfx layer lifetime scale color fade velocity drag texture atlas mesh reload preview play dash shock spark fire smoke electric explosion",
                    ImGui_ParticleEffects::IsModified());
                ImGui::TreePop();
            }
            Item(editor, Kind::LocalDisplay, {}, "Local display", "window mode borderless resolution frame rate fps limit display");
        }
    }

    // 選択オブジェクトの現在座標、体力、移動・アニメーション状態を表示する。
    void DrawDiagnostics(const ObjectBase& object)
    {
        if (!ImGui::CollapsingHeader("Runtime diagnostics")) return;

        const Vector3& position = object.GetTransform().GetPosition();
        ImGui::Text("Current position: %.3f, %.3f, %.3f", position.x, position.y, position.z);
        ImGui::Text("Active: %s", (object.IsActive()) ? "yes" : "no");
        if (const CharacterBase* character = dynamic_cast<const CharacterBase*>(&object))
        {
            ImGui::Text("Health: %d / %d", character->GetHealth(), character->GetMaxHealth());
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

    void DrawDroneProjectileCamera(SceneEditor& editor)
    {
        ImGui::SeparatorText("Drone projectile distance fade");
        static std::string s_Message;
        static bool s_IsLoadTried = false;
        const BarAction action = ImGui_SettingsBar::Draw("DroneProjectileCamera", "all drone projectiles", "assets/settings/lucian.json",
            editor.IsDroneProjectileCameraModified());
        // 主役がいない間は中性値のまま保存しないよう、先に設定ファイルから読む。
        if (action == BarAction::Reload || (!editor.IsDroneProjectileCameraLoaded() && !s_IsLoadTried))
        {
            s_IsLoadTried = true;
            editor.ReloadDroneProjectileCameraSettings(s_Message);
        }
        if (action == BarAction::Save && editor.IsDroneProjectileCameraLoaded())
        {
            editor.SaveDroneProjectileCameraSettings(s_Message);
        }
        if (!s_Message.empty())
        {
            ImGui::TextWrapped("%s", s_Message.c_str());
        }
        if (!editor.IsDroneProjectileCameraLoaded()) return;

        ImGui::TextDisabled("Changes apply to newly fired projectiles.");
        ImGui::PushID("DroneProjectileCamera");
        CameraInteractionSettings settings = editor.GetDroneProjectileCameraSettings();
        AlphaDitherParams defaults;
        if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
        {
            defaults = renderer->GetDefaultAlphaDither();
        }
        bool isChanged = ImGui_ModelAppearance::DrawCameraDistanceFade("Projectile distance fade", settings, defaults);
        if (isChanged)
        {
            editor.SetDroneProjectileCameraSettings(settings);
        }
        ImGui::PopID();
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
        ImGui::SeparatorText("When to stop");
        isChanged |= ImGui::Checkbox("When player hits enemy", &settings.IsEnemyHitEnabled);
        isChanged |= ImGui::Checkbox("When player is hit", &settings.IsPlayerHitEnabled);
        if (isChanged)
        {
            s_IsHitStopModified = true;
        }
    }

    void DrawLucianCombat(SceneEditor& editor)
    {
        ImGui::SeparatorText("Lock-on, Just Evade and Foot IK");
        const BarAction action = ImGui_SettingsBar::Draw("LucianCombat", "all Lucian", LucianDataLoader::kCharacterPath, s_IsLucianCombatModified);
        if (!s_IsLucianCombatLoaded || action == BarAction::Reload)
        {
            LucianCharacterData loaded;
            if (LucianDataLoader::LoadCharacter(loaded, s_LucianCombatMessage))
            {
                s_LucianCombat = std::move(loaded);
                s_IsLucianCombatLoaded = true;
                s_IsLucianCombatModified = false;
                s_LucianCombatMessage.clear();
            }
        }
        if (!s_IsLucianCombatLoaded)
        {
            ImGui::TextWrapped("%s", s_LucianCombatMessage.c_str());
            return;
        }
        if (action == BarAction::Save && LucianDataLoader::SaveCombatSettings(s_LucianCombat, s_LucianCombatMessage))
        {
            s_IsLucianCombatModified = false;
            s_LucianCombatMessage = "Saved. Restart the stage to apply.";
        }
        ImGui::TextDisabled("Saved settings apply after restarting the stage.");
        if (ImGui::Button("Restart stage##LucianCombat"))
        {
            editor.RequestStageRestart();
        }
        if (!s_LucianCombatMessage.empty())
        {
            ImGui::TextWrapped("%s", s_LucianCombatMessage.c_str());
        }
        bool isChanged = false;
        LucianLockOnSettings& lock = s_LucianCombat.LockOn;
        CameraLockFramingSettings& framing = s_LucianCombat.LockFraming;
        ImGui::PushID("LucianCombat");
        if (ImGui::TreeNode("Lock-on"))
        {
            isChanged |= ImGui::DragFloat("Acquire distance", &lock.AcquireDistance, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Release distance", &lock.ReleaseDistance, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::SliderFloat("Switch stick dead zone", &lock.SwitchStickDeadZone, 0.01f, 0.99f);
            isChanged |= ImGui::DragFloat("Attack assist distance", &lock.AttackAssistDistance, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("While locked on, ground A/B/C/heavy and air heavy attacks face the target instead of the stick when it is within this horizontal distance.");
            ImGui::TextDisabled("Release distance must be at least the acquire distance.");
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Camera framing"))
        {
            isChanged |= ImGui::DragFloat("Near look distance", &framing.NearLookDistance, 0.1f, 0.0f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Far look distance", &framing.FarLookDistance, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Minimum arm length", &framing.MinArmLength, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Maximum arm length", &framing.MaxArmLength, 0.1f, 0.01f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Arm distance scale", &framing.ArmDistanceScale, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Arm yaw rate", &framing.ArmYawSpeed, 0.1f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Arm yaw boost start (deg)", &framing.ArmYawBoostStartDegrees, 1.0f, 0.0f, 179.9f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("Horizontal angle error above which the lock-on camera starts orbiting faster.");
            isChanged |= ImGui::DragFloat("Arm yaw boost rate", &framing.ArmYawBoostRatePerSecond, 0.1f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("Extra orbit rate at 180 degrees of error. Set to zero to disable the boost.");
            isChanged |= ImGui::SliderFloat("Arm pitch (deg)", &framing.ArmPitchDegrees, -88.0f, 88.0f, "%.1f");
            ImGui::SetItemTooltip("Camera elevation the lock-on eases toward. Positive looks down. Also limited by the camera's min/max pitch.");
            isChanged |= ImGui::DragFloat("Arm pitch height scale", &framing.ArmPitchHeightScale, 0.01f, 0.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("How much of the angle up to the enemy is taken off the pitch. 0 ignores height, 1 looks up at the full angle.");
            isChanged |= ImGui::DragFloat("Arm pitch rate", &framing.ArmPitchSpeed, 0.1f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Arm length rate", &framing.ArmLengthSpeed, 0.1f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Lock look rate", &framing.LockLookSpeed, 0.1f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Lock look recenter rate", &framing.LockLookRecenterRatePerSecond, 0.1f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("Extra horizontal tracking when both characters are on the same side. Set to zero to disable it.");
            isChanged |= ImGui::DragFloat("Unlock look rate", &framing.UnlockLookSpeed, 0.1f, 0.01f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::TextDisabled("Far look distance must exceed near; maximum arm length must be at least minimum.");
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("Foot IK Tuning"))
        {
            FootIK::Settings& foot = s_LucianCombat.FootIK;
            isChanged |= ImGui::DragFloat("Search up", &foot.SearchUp, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Contact range", &foot.ContactRange, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Sole offset", &foot.SoleOffset, 0.01f);
            isChanged |= ImGui::SliderFloat("Position weight", &foot.PositionWeight, 0.0f, 1.0f);
            isChanged |= ImGui::SliderFloat("Rotation weight", &foot.RotationWeight, 0.0f, 1.0f);
            isChanged |= ImGui::DragFloat("Max pelvis drop", &foot.MaxPelvisDrop, 0.01f, 0.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("Lowers the hips so a foot can reach a lower floor (e.g. standing on a ledge). 0 disables it.");
            isChanged |= ImGui::DragFloat("Pelvis drop rate /s", &foot.PelvisDropRatePerSecond, 0.1f, 0.0f, 100.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetItemTooltip("How fast the hips follow the needed height. Higher is snappier; 0 follows instantly.");
            ImGui::TreePop();
        }
        if (s_IsJustEvadeFocusRequested)
        {
            ImGui::SetNextItemOpen(true);
        }
        if (ImGui::TreeNode("Just Evade"))
        {
            if (s_IsJustEvadeFocusRequested)
            {
                ImGui::SetScrollHereY(0.0f);
            }
            isChanged |= ImGui::DragFloat("Detection radius scale", &s_LucianCombat.JustEvade.RadiusScale, 0.01f, 0.01f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Message duration (sec)", &s_LucianCombat.JustEvade.MessageSeconds, 0.05f, 0.0f, 60.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Slow time scale", &s_LucianCombat.JustEvade.SlowTimeScale, 0.01f, 0.01f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            isChanged |= ImGui::DragFloat("Slow duration (sec)", &s_LucianCombat.JustEvade.SlowSeconds, 0.05f, 0.0f, 60.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::TreePop();
        }
        // 頁が実際に描かれたときにだけ消費する（分頁の切り替えが次のフレームになることがある）。
        s_IsJustEvadeFocusRequested = false;
        ImGui::PopID();
        if (isChanged)
        {
            s_IsLucianCombatModified = true;
            s_LucianCombatMessage.clear();
        }
    }

    // Lucian Editor の Appearance 分頁。主役がいなくても設定ファイルから読んで編集できる。
    void DrawLucianAppearance(SceneEditor& editor)
    {
        if (ImGui::Button("Edit player / sword / drone outlines"))
        {
            s_OutlineFocus = static_cast<int>(SceneObjectType::Lucian);
            editor.Select(Kind::Rendering);
            s_IsInspectorFocusRequested = true;
        }
        ImGui::SetItemTooltip("Outlines are shared per object type; opens them in the Inspector (Rendering).");
        ImGui::SeparatorText("Character look");
        static std::string s_Message;
        static bool s_IsLoadTried = false;
        const BarAction action = ImGui_SettingsBar::Draw("LucianEffects", "all Lucian", "assets/settings/rendering.json", editor.IsLucianModified());
        // 主役がいない間は中性値のまま保存しないよう、先に設定ファイルから読む。
        if (action == BarAction::Reload || (!editor.IsLucianLoaded() && !s_IsLoadTried))
        {
            s_IsLoadTried = true;
            std::string error;
            if (editor.ReloadLucianSettings(error))
            {
                s_Message = (action == BarAction::Reload) ? "Reloaded Lucian look." : "";
            }
            else
            {
                s_Message = error;
            }
        }
        if (action == BarAction::Save && editor.IsLucianLoaded() && editor.SaveLucianSettings(s_Message))
        {
            s_Message = "Saved Lucian look.";
        }
        if (!s_Message.empty())
        {
            ImGui::TextWrapped("%s", s_Message.c_str());
        }
        if (editor.IsLucianLoaded())
        {
            LucianRenderingSettings settings = editor.GetLucianSettings();
            if (ImGui_LucianRenderingSettings::Draw(settings))
            {
                editor.SetLucianSettings(settings);
            }
        }
        DrawDroneProjectileCamera(editor);
    }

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

    // F1 の配置操作。新規配置を始める Stage 頁と、選択物を動かす物件頁で出す。
    void DrawPlacement(SceneEditor& editor)
    {
        if (!ImGui::CollapsingHeader("Placement (F1)", ImGuiTreeNodeFlags_DefaultOpen)) return;
        if (!editor.IsEnabled())
        {
            ImGui::TextDisabled("Press F1 to use placement tools.");
            return;
        }
        editor.GetPlacementTool().DrawControls(editor);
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
        ImGui::BeginDisabled(isPlayer);
        std::string error;
        bool isChanged = ImGui::Checkbox("Active", &object.IsActive);
        ImGui::EndDisabled();
        if (isPlayer)
        {
            ImGui::TextWrapped("One active player is required; it cannot be duplicated, deleted or disabled.");
        }
        if (isPlayer || object.Type == SceneObjectType::EnemyRobot || object.Type == SceneObjectType::EnemyRobotRanged)
        {
            ImGui::TextWrapped("Position is the saved spawn. Editing also moves the current character.");
        }
        isChanged |= ImGui_Transform::Draw(object.InitialTransform, !AllowsFullRotation(object.Type), object.Type == SceneObjectType::StageCylinder);
        DrawPlacement(editor);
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
        case SceneObjectType::StagePlatform:
        case SceneObjectType::Goal:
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
            if (!object.IsCollisionOnly)
            {
                isChanged |= DrawPlatformAtlas(object);
            }
        }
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
        ImGui::TextDisabled("Tint is saved with the stage. Reset appearance keeps placement and geometry.");
        ImGui::SeparatorText("Camera interaction");
        ImGui::PushID("CameraInteraction");
        CameraInteractionSettings& interaction = object.CameraInteraction;
        const bool isGoal = object.Type == SceneObjectType::Goal;
        ImGui::BeginDisabled(!AllowsCameraQueries(object.Type));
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
            ImGui::TextDisabled("The goal sensor is ignored by the camera.");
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
        // 共通設定はこの頁に置かず、それぞれの頁へ移る。
        ImGui::SeparatorText("Shared settings");
        const std::string outlineLabel = std::string("Edit outline (all ") + ObjectTypeName(object.Type) + ")";
        if (ImGui::Button(outlineLabel.c_str()))
        {
            s_OutlineFocus = static_cast<int>(object.Type);
            editor.Select(Kind::Rendering);
            return;
        }
        if (object.Type == SceneObjectType::Lucian)
        {
            ImGui::SameLine();
            if (ImGui::Button("Open Lucian Editor"))
            {
                ImGui_LucianAnimationEditor::Open();
            }
        }
        if (object.Type == SceneObjectType::EnemyRobot || object.Type == SceneObjectType::EnemyRobotRanged)
        {
            ImGui::SameLine();
            if (ImGui::Button("Enemy settings (health, movement, attack)"))
            {
                editor.Select((object.Type == SceneObjectType::EnemyRobot) ? Kind::EnemyMelee : Kind::EnemyRanged);
                return;
            }
        }
        if (const std::shared_ptr<ObjectBase> live = game.GetSceneDefinitionApplier().FindObject(id))
        {
            DrawDiagnostics(*live);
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

    bool DrawRailPath(SceneDefinition& definition, StageAreaDefinition& area)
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
        isChanged |= SelectProfile("Camera profile", definition.CameraProfiles, area.CameraProfileId, true);
        isChanged |= SelectProfile("Lighting profile", definition.LightingProfiles, area.LightingProfileId, true);
        isChanged |= DrawMovement(area.MovementSettings, !area.RailPathId.empty());
        if (area.MovementSettings.Mode == AreaMovementMode::Rail)
        {
            SceneDefinition next = definition;
            const bool isRailChanged = DrawRailPath(next, area);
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
        ImGui::SetItemTooltip("カメラから遠い物ほど背景色になじませ、奥行きを出します。");
        isChanged |= ImGui::DragFloat("Fog start", &fog.Start, 0.5f, 0.0f, fog.End - 0.1f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("カメラからこの距離（ワールド単位）で霧がかかり始める。");
        isChanged |= ImGui::DragFloat("Fog end", &fog.End, 0.5f, fog.Start + 0.1f, 10000.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("この距離で霧の濃さが Fog strength に達する。");
        isChanged |= ImGui::SliderFloat("Fog strength", &fog.Strength, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("遠くで背景色へ混ぜる最大の割合。0 で霧なし。");
        if (!definition.Wind)
        {
            ImGui::TextDisabled("Dust needs a level wind (its flow direction).");
            return isChanged;
        }
        isChanged |= ImGui::Checkbox("Enable fog dust", &definition.VisualEffects.IsFogDustEnabled);
        ImGui::SetItemTooltip("風に流れる砂ぼこりで、遠くの霧の濃さにむらをつけます。距離霧が有効なときに表示されます。");
        isChanged |= ImGui::SliderFloat("Dust strength", &fog.DustStrength, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("霧の濃さを、風下へ流れる雑音で上下させる幅。0 で砂塵なし。霧のかかる所だけに見える。");
        isChanged |= ImGui::DragFloat("Dust scale", &fog.DustScale, 0.001f, 0.005f, 0.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("砂塵の塊の細かさ。大きいほど塊が小さい（0.03 で約 33 単位の塊）。砂塵を使う時は 0 にできない。");
        if (fog.DustStrength > 0.0f && fog.DustScale <= 0.0f)
        {
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "Set Dust scale to use dust.");
        }
        isChanged |= ImGui::DragFloat("Dust speed", &fog.DustSpeed, 0.1f, 0.0f, 50.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("砂塵が風下へ流れる速さ（ワールド単位/秒）。");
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
        DustVeilSettings& veil = *definition.DustVeil;
        bool isChanged = ImGui::Checkbox("Enable dust veil", &definition.VisualEffects.IsDustVeilEnabled);
        ImGui::SetItemTooltip("地面近くを風に沿って流れる、薄い砂ぼこりの層を表示します。");
        isChanged |= ImGui::ColorEdit3("Veil color", &veil.Color.x, ImGuiColorEditFlags_Float);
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
        if (definition.Wind)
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
            ImGui::SetItemTooltip("キャラクターが歩いたり着地したりした跡を、砂の上に表示します。");
        }
        return isChanged;
    }

    void DrawStage(SceneEditor& editor)
    {
        DrawPlacement(editor);
        SceneDefinition definition = editor.GetDefinition();
        bool isChanged = EditText("Stage name", definition.Name);
        ImGui::SetItemTooltip("ステージの名前。保存ファイル名とは別の表示用の名前。");
        isChanged |= SelectProfile("Default camera", definition.CameraProfiles, definition.DefaultCameraProfileId, false);
        ImGui::SetItemTooltip("Area の外、またはカメラ profile を指定していない Area で使うカメラ設定。");
        isChanged |= SelectProfile("Default lighting", definition.LightingProfiles, definition.DefaultLightingProfileId, false);
        ImGui::SetItemTooltip("Area の外、または光源 profile を指定していない Area で使う光源と Toon の設定。");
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
                DrawContents(editor);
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
                if (kind == Kind::Rendering)
                {
                    DrawRendering(editor, game);
                }
                else if (kind == Kind::HitCameraShake || kind == Kind::CameraOcclusion)
                {
                    DrawGameplayCamera(editor, game, kind == Kind::HitCameraShake);
                }
                else if (kind == Kind::LocalDisplay)
                {
                    DrawLocalDisplay(game);
                }
                else if (kind == Kind::HitStop)
                {
                    DrawHitStop(editor);
                }
                else if (kind == Kind::Particles)
                {
                    const std::shared_ptr<PlayableCharacterBase> player = game.GetSceneDefinitionApplier().GetPlayer();
                    ImGui_ParticleEffects::Draw(editor, player.get());
                }
                else if (kind == Kind::EnemyMelee)
                {
                    ImGui_CombatSettings::DrawEnemyMelee(editor);
                }
                else if (kind == Kind::EnemyRanged)
                {
                    ImGui_CombatSettings::DrawEnemyRanged(editor);
                }
                else if (kind == Kind::EnemyAnimations)
                {
                    ImGui_CombatSettings::DrawEnemyAnimations(editor);
                }
                else if (kind == Kind::Bullets)
                {
                    ImGui_CombatSettings::DrawBullets(editor);
                }
                else if (editor.HasDefinition())
                {
                    Scope("this stage (saved with the stage file)");
                    switch (kind)
                    {
                    case Kind::Stage: DrawStage(editor); break;
                    case Kind::Object: DrawObject(editor, game); break;
                    case Kind::Area: DrawArea(editor); break;
                    case Kind::CameraProfile: DrawProfile(editor, true); break;
                    case Kind::LightingProfile: DrawProfile(editor, false); break;
                    default: break;
                    }
                }
                else
                {
                    ImGui::TextDisabled("Open a stage from Scene Contents.");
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

// 無名名前空間の同名関数を呼ぶ。修飾しないと自分自身を呼んでしまう。
void ImGui_SceneEditor::DrawLucianCombat(SceneEditor& editor) { ::DrawLucianCombat(editor); }
void ImGui_SceneEditor::DrawLucianAppearance(SceneEditor& editor) { ::DrawLucianAppearance(editor); }
bool ImGui_SceneEditor::IsLucianCombatModified() { return s_IsLucianCombatModified; }
