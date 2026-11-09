#include "Tools/Editor/Scene/ImGui_SceneEditor.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <string>

#include <imgui.h>

#include "Core/Game.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Settings/RenderingSettingsLoader.h"

#include "Object/Character/Lucian/LucianCharacter.h"

#include "File/AssetPath.h"

#include "Tools/Editor/Character/ImGui_LucianAnimationEditor.h"
#include "Tools/Editor/Rendering/ImGui_LucianRenderingSettings.h"
#include "Tools/Editor/Rendering/ImGui_ModelAppearance.h"
#include "Tools/Editor/Rendering/ImGui_PostProcessSettings.h"
#include "Tools/Editor/Rendering/ImGui_ShadowSettings.h"
#include "Tools/Editor/Scene/ImGui_AreaSettings.h"
#include "Tools/Editor/Scene/ImGui_Transform.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_ToolLayout.h"

using namespace DirectX::SimpleMath;

namespace
{
    using Kind = EditorSelection::Kind;
    enum class FileAction { None, New, Load, SaveAs };
    struct FileControls
    {
        std::string Path = "assets/stage/v2_test.json";
        std::string Source;
        std::string PendingPath;
        FileAction Pending = FileAction::None;
    };
    FileControls s_Files;
    ImGuiTextFilter s_Filter;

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

    bool DrawMovement(AreaMovementSettings& settings)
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
        }
        isChanged |= ImGui::Checkbox("Align to rail while moving", &settings.IsRailAlignmentEnabled);
        ImGui::SetItemTooltip("移動中、キャラクターをレールの線へ少しずつ寄せる。");
        if (settings.Mode == AreaMovementMode::Rail || settings.IsRailAlignmentEnabled)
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
        ImGui::TextWrapped("Changes appear immediately. Save keeps only this stage file; shared settings use their own Save buttons.");
        if (!editor.GetMessage().empty())
        {
            ImGui::TextWrapped("%s", editor.GetMessage().c_str());
        }
    }

    void Item(SceneEditor& editor, Kind kind, const std::string& id, const std::string& label)
    {
        if (!s_Filter.PassFilter(label.c_str())) return;

        const EditorSelection& selected = editor.GetSelection();
        ImGui::PushID(static_cast<int>(kind));
        if (ImGui::Selectable(label.c_str(), selected.Type == kind && selected.Id == id))
        {
            editor.Select(kind, id);
        }
        ImGui::PopID();
    }

    // Inspector と独立パネルで同じ設定・保存処理を使う。
    void DrawRendering(SceneEditor& editor, Game& game)
    {
        const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
        if (!renderer)
        {
            ImGui::TextDisabled("Renderer is unavailable.");
            return;
        }
        std::string message;
        ImGui::SeparatorText("Shadow");
        if (ImGui_ShadowSettings::Draw(game.GetShadowMapPass(), *renderer, message))
        {
            editor.MarkRenderingModified();
        }
        if (ImGui_PostProcessSettings::Draw(game.GetPostProcessPipeline()))
        {
            editor.MarkRenderingModified();
        }
        ImGui::Separator();
        if (ImGui::Button("Save rendering settings"))
        {
            editor.SaveRenderingSettings(game.GetShadowMapPass(), game.GetPostProcessPipeline(), message);
        }
        ImGui::SameLine();
        if (ImGui::Button("Reload saved rendering settings"))
        {
            editor.ReloadRenderingSettings(game, message);
        }
        ImGui::TextUnformatted((editor.IsRenderingModified()) ? "Unsaved rendering changes" : "Rendering settings saved");
        ImGui::TextDisabled("%s", RenderingSettingsLoader::kPath);
        if (!message.empty())
        {
            editor.SetMessage(message);
        }
    }

    // 検索付きの配置一覧を描き、Inspector の選択対象を切り替える。
    void DrawContents(SceneEditor& editor)
    {
        DrawFiles(editor);
        if (!editor.HasDefinition()) return;

        s_Filter.Draw("Search", -1.0f);
        Item(editor, Kind::Stage, {}, "Stage settings");
        Item(editor, Kind::Rendering, {}, "Global rendering settings");
        static int s_ObjectType = 0;
        ImGui::Combo("New type", &s_ObjectType, "Ground\0Platform\0Ramp\0Cylinder\0Enemy Robot (Melee)\0Enemy Robot (Ranged)\0Goal\0");
        std::string error;
        if (ImGui::Button("Add object"))
        {
            // 一覧は Lucian を飛ばすため、それ以降の項目は種類の値を一つずらす。
            const SceneObjectType type = (s_ObjectType >= 4) ? static_cast<SceneObjectType>(s_ObjectType + 1) : static_cast<SceneObjectType>(s_ObjectType);
            editor.AddObject(type, error);
            editor.SetMessage(error);
        }
        ImGui::SameLine();
        if (ImGui::Button("Add area"))
        {
            editor.AddArea();
        }
        const SceneDefinition& definition = editor.GetDefinition();
        if (ImGui::TreeNodeEx("Objects", ImGuiTreeNodeFlags_DefaultOpen))
        {
            for (const SceneObjectDefinition& object : definition.Objects)
                Item(editor, Kind::Object, object.Id, object.Id + " (" + ObjectTypeName(object.Type) + ")" + ((object.IsActive) ? "" : " [inactive]"));
            ImGui::TreePop();
        }
        if (ImGui::TreeNodeEx("Areas", ImGuiTreeNodeFlags_DefaultOpen))
        {
            for (const StageAreaDefinition& area : definition.StageAreas) Item(editor, Kind::Area, area.Id, area.Id);
            ImGui::TreePop();
        }
        if (ImGui::TreeNodeEx("Camera profiles", ImGuiTreeNodeFlags_DefaultOpen))
        {
            for (const auto& [id, settings] : definition.CameraProfiles) { (void)settings; Item(editor, Kind::CameraProfile, id, id); }
            ImGui::TreePop();
        }
        if (ImGui::TreeNodeEx("Lighting profiles", ImGuiTreeNodeFlags_DefaultOpen))
        {
            for (const auto& [id, settings] : definition.LightingProfiles) { (void)settings; Item(editor, Kind::LightingProfile, id, id); }
            ImGui::TreePop();
        }
    }

    // 選択オブジェクトの現在座標、体力、移動・アニメーション状態を表示する。
    void DrawDiagnostics(const ObjectBase& object)
    {
        if (!ImGui::CollapsingHeader("Runtime diagnostics")) return;

        const Vector3& position = object.GetTransform().GetPosition();
        ImGui::Text("Current position: %.3f, %.3f, %.3f", position.x, position.y, position.z);
        ImGui::Text("Active: %s", (object.IsActive()) ? "yes" : "no");
        if (const LucianCharacter* character = dynamic_cast<const LucianCharacter*>(&object))
        {
            ImGui::Text("Health: %d / %d", character->GetHealth(), character->GetMaxHealth());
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
        ImGui::SeparatorText("Drone projectile camera");
        ImGui::TextDisabled("Changes apply to newly fired projectiles.");
        ImGui::PushID("DroneProjectileCamera");
        CameraInteractionSettings settings = editor.GetDroneProjectileCameraSettings();
        AlphaDitherParams defaults;
        if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
        {
            defaults = renderer->GetDefaultAlphaDither();
        }
        bool isChanged = ImGui::Checkbox("Camera collision", &settings.IsCollisionEnabled);
        isChanged |= ImGui::Checkbox("Fade when occluding player", &settings.IsOcclusionFadeEnabled);
        isChanged |= ImGui_ModelAppearance::DrawCameraDistanceFade("Projectile distance fade", settings, defaults);
        if (isChanged)
        {
            editor.SetDroneProjectileCameraSettings(settings);
        }
        if (ImGui::Button("Save projectile camera"))
        {
            std::string message;
            editor.SaveDroneProjectileCameraSettings(message);
            editor.SetMessage(message);
        }
        ImGui::SameLine();
        if (ImGui::Button("Reload projectile camera"))
        {
            std::string message;
            editor.ReloadDroneProjectileCameraSettings(message);
            editor.SetMessage(message);
        }
        ImGui::TextUnformatted(editor.IsDroneProjectileCameraModified() ? "Unsaved projectile camera changes" : "Projectile camera settings saved");
        ImGui::PopID();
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
        if (ImGui::Button("Duplicate"))
        {
            editor.DuplicateObject(id, error);
            editor.SetMessage(error);
            ImGui::EndDisabled();
            return;
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete"))
        {
            editor.RemoveObject(id, error);
            editor.SetMessage(error);
            ImGui::EndDisabled();
            return;
        }
        bool isChanged = ImGui::Checkbox("Active", &object.IsActive);
        ImGui::EndDisabled();
        if (isPlayer)
        {
            ImGui::TextWrapped("One active player is required; it cannot be duplicated, deleted or disabled.");
        }
        if (isPlayer || object.Type == SceneObjectType::EnemyRobot || object.Type == SceneObjectType::EnemyRobotRanged)
        {
            ImGui::TextWrapped("Position is the saved spawn. Editing also moves the current character; gameplay continues.");
        }
        ImGui::SeparatorText("Camera interaction");
        ImGui::PushID("CameraInteraction");
        CameraInteractionSettings& interaction = object.CameraInteraction;
        const bool isGoal = object.Type == SceneObjectType::Goal;
        ImGui::BeginDisabled(!AllowsCameraQueries(object.Type));
        isChanged |= ImGui::Checkbox("Camera collision", &interaction.IsCollisionEnabled);
        isChanged |= ImGui::Checkbox("Fade when occluding player", &interaction.IsOcclusionFadeEnabled);
        ImGui::EndDisabled();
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
        isChanged |= ImGui_Transform::Draw(object.InitialTransform, true, object.Type == SceneObjectType::StageCylinder);
        ImGui::SeparatorText("Original Size");
        switch (object.Type)
        {
        case SceneObjectType::StageGround:
        {
            float size[] = {object.Size.x, object.Size.z};
            if (ImGui::DragFloat2("Width / depth", size, 0.05f, 0.01f, 10000.0f))
            {
                object.Size.x = size[0];
                object.Size.z = size[1];
                isChanged = true;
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
        if (isChanged)
        {
            editor.UpdateObject(object, error);
            editor.SetMessage(error);
        }
        // 外輪郭は同じ種類のオブジェクトで共有し、配置とは別に rendering.json へ保存する。
        ImGui::SeparatorText("Outline");
        ObjectOutlineSettings outlines = editor.GetOutlineSettings();
        bool isOutlineChanged = ImGui_ModelAppearance::DrawOutline(outlines.Get(object.Type));
        if (object.Type == SceneObjectType::Lucian)
        {
            // 剣とドローンは Lucian が持つ別 class。同じ入力名を区別するため ID を分ける。
            ImGui::SeparatorText("Sword outline (LucianSword)");
            ImGui::PushID("LucianSword");
            isOutlineChanged |= ImGui_ModelAppearance::DrawOutline(outlines.LucianSword);
            ImGui::PopID();
            ImGui::SeparatorText("Drone outline (LucianDrone)");
            ImGui::PushID("LucianDrone");
            isOutlineChanged |= ImGui_ModelAppearance::DrawOutline(outlines.LucianDrone);
            ImGui::PopID();
            ImGui::Separator();
        }
        if (isOutlineChanged)
        {
            editor.SetOutlineSettings(outlines);
        }
        if (ImGui::Button("Save outline"))
        {
            std::string message;
            editor.SaveOutlineSettings(message);
            editor.SetMessage(message);
        }
        ImGui::SameLine();
        if (ImGui::Button("Reload saved outline"))
        {
            std::string message;
            editor.ReloadOutlineSettings(message);
            editor.SetMessage(message);
        }
        ImGui::TextUnformatted((editor.IsOutlineModified()) ? "Unsaved outline changes" : "Outlines saved");
        ImGui::TextDisabled("Shared by all %s objects: %s outline", ObjectTypeName(object.Type), RenderingSettingsLoader::kPath);
        if (const std::shared_ptr<ObjectBase> live = game.GetSceneDefinitionApplier().FindObject(id))
        {
            DrawDiagnostics(*live);
            if (dynamic_cast<LucianCharacter*>(live.get()))
            {
                LucianRenderingSettings settings = editor.GetLucianSettings();
                if (ImGui_LucianRenderingSettings::Draw(settings))
                {
                    editor.SetLucianSettings(settings);
                }
                if (ImGui::Button("Save Lucian effects"))
                {
                    editor.SaveLucianSettings(error);
                    editor.SetMessage(error);
                }
                ImGui::SameLine();
                if (ImGui::Button("Reload effects"))
                {
                    editor.ReloadLucianSettings(error);
                    editor.SetMessage(error);
                }
                ImGui::TextUnformatted((editor.IsLucianModified()) ? "Unsaved Lucian effect changes" : "Lucian effects saved");
                DrawDroneProjectileCamera(editor);
                if (ImGui::Button("Edit actions / animations"))
                {
                    ImGui_LucianAnimationEditor::Open();
                }
            }
        }
        else
        {
            ImGui::TextWrapped("This object is not present in the running world. Its authored configuration is preserved.");
        }
    }

    void DrawArea(SceneEditor& editor)
    {
        const SceneDefinition& definition = editor.GetDefinition();
        const std::string id = editor.GetSelection().Id;
        const StageAreaDefinition* found = definition.FindArea(id);
        if (!found) return;

        StageAreaDefinition area = *found;
        std::string error;
        if (ImGui::Button("Duplicate"))
        {
            editor.DuplicateArea(id, error);
            editor.SetMessage(error);
            return;
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete"))
        {
            editor.RemoveArea(id, error);
            editor.SetMessage(error);
            return;
        }
        bool isChanged = ImGui::DragFloat3("Bounds min", &area.Bounds.Min.x, 0.05f);
        isChanged |= ImGui::DragFloat3("Bounds max", &area.Bounds.Max.x, 0.05f);
        isChanged |= ImGui::InputInt("Priority", &area.Priority);
        ImGui::TextDisabled("Highest priority wins; later areas win ties.");
        isChanged |= SelectProfile("Camera profile", definition.CameraProfiles, area.CameraProfileId, true);
        isChanged |= SelectProfile("Lighting profile", definition.LightingProfiles, area.LightingProfileId, true);
        isChanged |= DrawMovement(area.MovementSettings);
        if (isChanged)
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
    }

    void DrawStage(SceneEditor& editor)
    {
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
        bool& isRendering = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Rendering);
        if (isRendering)
        {
            if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Rendering), &isRendering))
            {
                ImGui::PushItemWidth(-150.0f);
                DrawRendering(editor, game);
                ImGui::TextWrapped("%s", editor.GetMessage().c_str());
                ImGui::PopItemWidth();
            }
            ImGui::End();
        }
        bool& isInspector = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Inspector);
        if (isInspector)
        {
            if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Inspector), &isInspector))
            {
                ImGui::PushItemWidth(-150.0f);
                if (editor.HasDefinition())
                {
                    switch (editor.GetSelection().Type)
                    {
                    case Kind::Stage: DrawStage(editor); break;
                    case Kind::Object: DrawObject(editor, game); break;
                    case Kind::Area: DrawArea(editor); break;
                    case Kind::CameraProfile: DrawProfile(editor, true); break;
                    case Kind::LightingProfile: DrawProfile(editor, false); break;
                    case Kind::Rendering:
                    {
                        DrawRendering(editor, game);
                        break;
                    }
                    }
                }
                else
                {
                    ImGui::TextDisabled("Open a stage from Scene Contents.");
                }
                ImGui::PopItemWidth();
            }
            ImGui::End();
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
