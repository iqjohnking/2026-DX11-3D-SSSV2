#include "ImGui_SceneEditor.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <imgui.h>
#include "SceneEditor.h"
#include "Game.h"
#include "Camera.h"
#include "Renderer.h"
#include "ResourceManager.h"
#include "RenderingSettingsLoader.h"
#include "LucianCharacter.h"
#include "ImGui_LucianAnimationEditor.h"
#include "CollisionDebugDrawer.h"
#include "ImGui_ToolLayout.h"
#include "ImGui_Transform.h"
#include "ImGui_AreaSettings.h"
#include "ImGui_ModelAppearance.h"
#include "ImGui_PostProcessSettings.h"
#include "ImGui_LucianRenderingSettings.h"
#include "ImGui_ShadowSettings.h"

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
    bool s_ShowAreaBounds = true;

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
        std::string& selected, bool allowDefault)
    {
        bool changed = false;
        const char* preview = (selected.empty()) ? "Scene default" : selected.c_str();
        if (ImGui::BeginCombo(label, preview))
        {
            if (allowDefault && ImGui::Selectable("Scene default", selected.empty()))
            {
                selected.clear();
                changed = true;
            }
            for (const auto& [id, settings] : profiles)
            {
                (void)settings;
                if (ImGui::Selectable(id.c_str(), selected == id))
                {
                    selected = id;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        return changed;
    }

    bool DrawMovement(AreaMovementSettings& settings)
    {
        auto mode = static_cast<int>(settings.Mode);
        bool changed = ImGui::Combo("Movement mode", &mode, "Free3D\0SideAxis\0TopDown2D\0Rail\0");
        if (changed) settings.Mode = static_cast<AreaMovementMode>(mode);
        if (settings.Mode == AreaMovementMode::SideAxis)
            changed |= ImGui::DragFloat3("Move axis (XZ)", &settings.MoveAxis.x, 0.01f);
        changed |= ImGui::Checkbox("Align to rail while moving", &settings.EnableRailAlign);
        if (settings.Mode == AreaMovementMode::Rail || settings.EnableRailAlign)
        {
            changed |= ImGui::DragFloat3("Rail point", &settings.RailPoint.x, 0.05f);
            changed |= ImGui::DragFloat3("Rail axis (XZ)", &settings.RailAxis.x, 0.01f);
            changed |= ImGui::DragFloat("Rail align speed", &settings.RailAlignSpeed, 0.1f, 0.0f, 1000.0f);
        }
        changed |= ImGui::DragFloat("Direction hold (sec)", &settings.DirectionHoldSeconds, 0.05f, 0.0f, 60.0f);
        changed |= ImGui::DragFloat("Hold break angle (deg)", &settings.DirectionHoldBreakAngleDegrees, 0.5f, 0.0f, 180.0f);
        return changed;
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
            if (editor.Load(s_Files.PendingPath, message)) message = "Loaded stage; rebuilding the world.";
            editor.SetMessage(message);
        }
        if (action == FileAction::SaveAs) editor.RequestSave(s_Files.PendingPath);
    }

    void RequestFileAction(SceneEditor& editor, FileAction action)
    {
        s_Files.Pending = action;
        s_Files.PendingPath = s_Files.Path;
        bool confirm = editor.IsModified() && (action == FileAction::New || action == FileAction::Load);
        if (action == FileAction::SaveAs && s_Files.PendingPath != editor.GetSourcePath())
        {
            std::string resolved, message;
            if (!ResourceManager::ResolvePath(s_Files.PendingPath, resolved, message))
            {
                editor.SetMessage(message);
                s_Files.Pending = FileAction::None;
                return;
            }
            std::error_code error;
            confirm = std::filesystem::exists(std::filesystem::path(std::u8string(resolved.begin(), resolved.end())), error);
            if (error) { editor.SetMessage(error.message()); s_Files.Pending = FileAction::None; return; }
        }
        if (confirm) ImGui::OpenPopup("Confirm stage file action");
        else ExecuteFileAction(editor);
    }

    // 新規作成、読み込み、保存の操作と確認ダイアログを描く。
    void DrawFiles(SceneEditor& editor)
    {
        if (s_Files.Source != editor.GetSourcePath())
        {
            s_Files.Source = editor.GetSourcePath();
            if (!s_Files.Source.empty()) s_Files.Path = s_Files.Source;
        }
        EditText("JSON path", s_Files.Path);
        if (ImGui::BeginCombo("Stage files", "assets/stage/*.json"))
        {
            std::string resolved, message;
            if (ResourceManager::ResolvePath("assets/stage", resolved, message))
            {
                std::error_code error;
                std::filesystem::directory_iterator files(std::filesystem::path(std::u8string(resolved.begin(), resolved.end())), error);
                const std::filesystem::directory_iterator end;
                for (; !error && files != end; files.increment(error))
                {
                    if (!files->is_regular_file(error) || files->path().extension() != L".json") continue;
                    const std::u8string utf8 = files->path().filename().u8string();
                    const std::string name(utf8.begin(), utf8.end());
                    if (ImGui::Selectable(name.c_str())) s_Files.Path = "assets/stage/" + name;
                }
                if (error) ImGui::TextWrapped("%s", error.message().c_str());
            }
            else ImGui::TextWrapped("%s", message.c_str());
            ImGui::EndCombo();
        }
        if (ImGui::Button("New stage")) RequestFileAction(editor, FileAction::New);
        ImGui::SameLine();
        if (ImGui::Button("Open")) RequestFileAction(editor, FileAction::Load);
        ImGui::BeginDisabled(!editor.HasDefinition());
        if (ImGui::Button("Save"))
        {
            if (editor.GetSourcePath().empty() || s_Files.Path != editor.GetSourcePath()) RequestFileAction(editor, FileAction::SaveAs);
            else editor.RequestSave(editor.GetSourcePath());
        }
        ImGui::SameLine();
        if (ImGui::Button("Save as")) RequestFileAction(editor, FileAction::SaveAs);
        ImGui::EndDisabled();
        if (ImGui::BeginPopupModal("Confirm stage file action", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted((s_Files.Pending == FileAction::SaveAs) ? "Replace the existing JSON file?" : "Discard unsaved stage changes?");
            if (ImGui::Button("Continue")) { ExecuteFileAction(editor); ImGui::CloseCurrentPopup(); }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) { s_Files.Pending = FileAction::None; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
        ImGui::TextUnformatted((editor.IsModified()) ? "Unsaved stage changes" : "Stage saved");
        ImGui::TextWrapped("Changes appear immediately. Save keeps only this stage file; shared settings use their own Save buttons.");
        if (!editor.GetMessage().empty()) ImGui::TextWrapped("%s", editor.GetMessage().c_str());
    }

    void Item(SceneEditor& editor, Kind kind, const std::string& id, const std::string& label)
    {
        if (!s_Filter.PassFilter(label.c_str())) return;
        const EditorSelection& selected = editor.GetSelection();
        ImGui::PushID(static_cast<int>(kind));
        if (ImGui::Selectable(label.c_str(), selected.Type == kind && selected.Id == id)) editor.Select(kind, id);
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
        if (ImGui_ShadowSettings::Draw(game.GetShadowMapPass(), *renderer, message)) editor.MarkRenderingModified();
        if (ImGui_PostProcessSettings::Draw(game.GetPostProcessPipeline())) editor.MarkRenderingModified();
        ImGui::Separator();
        if (ImGui::Button("Save rendering settings"))
            editor.SaveRenderingSettings(game.GetShadowMapPass(), game.GetPostProcessPipeline(), message);
        ImGui::SameLine();
        if (ImGui::Button("Reload saved rendering settings"))
            editor.ReloadRenderingSettings(game, message);
        ImGui::TextUnformatted((editor.IsRenderingModified()) ? "Unsaved rendering changes" : "Rendering settings saved");
        ImGui::TextDisabled("%s", RenderingSettingsLoader::kPath);
        if (!message.empty()) editor.SetMessage(message);
    }

    // 検索付きの配置一覧を描き、Inspector の選択対象を切り替える。
    void DrawContents(SceneEditor& editor)
    {
        DrawFiles(editor);
        if (!editor.HasDefinition()) return;
        s_Filter.Draw("Search", -1.0f);
        Item(editor, Kind::Stage, {}, "Stage settings");
        Item(editor, Kind::Rendering, {}, "Global rendering settings");
        static int objectType = 0;
        ImGui::Combo("New type", &objectType, "Ground\0Platform\0Ramp\0Cylinder\0Enemy Robot (Melee)\0Enemy Robot (Ranged)\0Goal\0");
        std::string error;
        if (ImGui::Button("Add object"))
        {
            // 一覧は Lucian を飛ばすため、それ以降の項目は種類の値を一つずらす。
            const SceneObjectType type = (objectType >= 4) ? static_cast<SceneObjectType>(objectType + 1) : static_cast<SceneObjectType>(objectType);
            editor.AddObject(type, error);
            editor.SetMessage(error);
        }
        ImGui::SameLine();
        if (ImGui::Button("Add area")) editor.AddArea();
        const SceneDefinition& definition = editor.GetDefinition();
        if (ImGui::TreeNodeEx("Objects", ImGuiTreeNodeFlags_DefaultOpen))
        {
            for (const SceneObjectDefinition& object : definition.Objects)
                Item(editor, Kind::Object, object.Id, object.Id + " (" + ObjectTypeName(object.Type) + ")" + ((object.Active) ? "" : " [inactive]"));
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

    // 選択物件の現在座標、体力、移動・アニメーション状態を表示する。
    void DrawDiagnostics(const ObjectBase& object)
    {
        if (!ImGui::CollapsingHeader("Runtime diagnostics")) return;
        const Vector3& position = object.GetTransform().GetPosition();
        ImGui::Text("Current position: %.3f, %.3f, %.3f", position.x, position.y, position.z);
        ImGui::Text("Active: %s", (object.IsActive()) ? "yes" : "no");
        if (const auto* character = dynamic_cast<const LucianCharacter*>(&object))
        {
            ImGui::Text("Health: %d / %d", character->GetHealth(), character->GetMaxHealth());
            const CharacterMovementComponent& movement = character->GetMovement();
            const Vector3 velocity = movement.GetVelocity();
            ImGui::Text("Grounded: %s", (movement.IsGrounded()) ? "yes" : "no");
            ImGui::Text("Velocity: %.3f, %.3f, %.3f", velocity.x, velocity.y, velocity.z);
            const LucianAnimationController& animation = character->GetAnimationController();
            ImGui::Text("Action: %s (%.3f)", LucianAnimationController::GetStateName(animation.GetState()), animation.GetNormalizedTime());
            ImGui::Text("Displayed: %s (%.3f)", LucianAnimationController::GetStateName(animation.GetDisplayState()), animation.GetDisplayNormalizedTime());
        }
    }

    // 選択した物件の配置・形状・外観と、キャラクター共通設定を編集する。
    void DrawObject(SceneEditor& editor, Game& game)
    {
        const SceneDefinition& definition = editor.GetDefinition();
        const std::string id = editor.GetSelection().Id;
        const auto found = std::find_if(definition.Objects.begin(), definition.Objects.end(),
            [&id](const SceneObjectDefinition& object) { return object.Id == id; });
        if (found == definition.Objects.end()) { ImGui::TextDisabled("Object was removed."); return; }
        SceneObjectDefinition object = *found;
        const bool player = object.Id == definition.PlayerId;
        ImGui::Text("%s (%s)", object.Id.c_str(), ObjectTypeName(object.Type));
        ImGui::BeginDisabled(player);
        std::string error;
        if (ImGui::Button("Duplicate")) { editor.DuplicateObject(id, error); editor.SetMessage(error); ImGui::EndDisabled(); return; }
        ImGui::SameLine();
        if (ImGui::Button("Delete")) { editor.RemoveObject(id, error); editor.SetMessage(error); ImGui::EndDisabled(); return; }
        bool changed = ImGui::Checkbox("Active", &object.Active);
        ImGui::EndDisabled();
        if (player) ImGui::TextWrapped("One active player is required; it cannot be duplicated, deleted or disabled.");
        if (player || object.Type == SceneObjectType::EnemyRobot || object.Type == SceneObjectType::EnemyRobotRanged)
            ImGui::TextWrapped("Position is the saved spawn. Editing also moves the current character; gameplay continues.");
        changed |= ImGui_Transform::Draw(object.InitialTransform, true, object.Type == SceneObjectType::StageCylinder);
        ImGui::SeparatorText("Original Size");
        switch (object.Type)
        {
        case SceneObjectType::StageGround:
        {
            float size[] = {object.Size.x, object.Size.z};
            if (ImGui::DragFloat2("Width / depth", size, 0.05f, 0.01f, 10000.0f))
            { object.Size.x = size[0]; object.Size.z = size[1]; changed = true; }
            break;
        }
        case SceneObjectType::StagePlatform:
        case SceneObjectType::Goal:
            changed |= ImGui::DragFloat3("Width / height / depth", &object.Size.x, 0.05f, 0.01f, 10000.0f);
            break;
        case SceneObjectType::StageCylinder:
            changed |= ImGui::DragFloat("Radius", &object.Radius, 0.05f, 0.01f, 10000.0f);
            changed |= ImGui::DragFloat("Height", &object.Size.y, 0.05f, 0.01f, 10000.0f);
            break;
        case SceneObjectType::StageRamp:
            changed |= ImGui::DragFloat("Width", &object.Size.x, 0.05f, 0.01f, 10000.0f);
            changed |= ImGui::DragFloat("Height", &object.Size.y, 0.05f, 0.01f, 10000.0f);
            changed |= ImGui::DragFloat("Bottom length", &object.BottomLength, 0.05f, 0.01f, 10000.0f);
            changed |= ImGui::DragFloat("Top length", &object.TopLength, 0.05f, 0.01f, object.BottomLength);
            changed |= ImGui::SliderFloat("Top position", &object.TopPosition, 0.0f, 1.0f);
            break;
        default: ImGui::TextDisabled("Geometry comes from the character model."); break;
        }
        const SceneObjectAppearanceSettings* defaults = game.GetSceneDefinitionApplier().GetDefaultAppearance(id);
        SceneObjectAppearanceSettings appearance = object.Appearance.value_or((defaults) ? *defaults : SceneObjectAppearanceSettings{});
        if (ImGui_ModelAppearance::Draw(appearance)) { object.Appearance = appearance; changed = true; }
        if (ImGui::Button("Reset appearance")) { object.Appearance.reset(); changed = true; }
        ImGui::TextDisabled("Tint is saved with the stage. Reset appearance keeps placement and geometry.");
        if (changed) { editor.UpdateObject(object, error); editor.SetMessage(error); }
        // 外輪郭は同じ種類の物件で共有し、配置とは別に rendering.json へ保存する。
        ImGui::SeparatorText("Outline");
        ObjectOutlineSettings outlines = editor.GetOutlineSettings();
        bool outlineChanged = ImGui_ModelAppearance::DrawOutline(outlines.Get(object.Type));
        if (object.Type == SceneObjectType::Lucian)
        {
            // 剣と無人機は Lucian が持つ別 class。同じ入力名を区別するため ID を分ける。
            ImGui::SeparatorText("Sword outline (LucianSword)");
            ImGui::PushID("LucianSword");
            outlineChanged |= ImGui_ModelAppearance::DrawOutline(outlines.LucianSword);
            ImGui::PopID();
            ImGui::SeparatorText("Drone outline (LucianDrone)");
            ImGui::PushID("LucianDrone");
            outlineChanged |= ImGui_ModelAppearance::DrawOutline(outlines.LucianDrone);
            ImGui::PopID();
            ImGui::Separator();
        }
        if (outlineChanged) editor.SetOutlineSettings(outlines);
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
        const std::shared_ptr<ObjectBase> live = game.GetSceneDefinitionApplier().FindObject(id);
        if (live)
        {
            DrawDiagnostics(*live);
            if (dynamic_cast<LucianCharacter*>(live.get()))
            {
                LucianRenderingSettings settings = editor.GetLucianSettings();
                if (ImGui_LucianRenderingSettings::Draw(settings)) editor.SetLucianSettings(settings);
                if (ImGui::Button("Save Lucian effects")) { editor.SaveLucianSettings(error); editor.SetMessage(error); }
                ImGui::SameLine();
                if (ImGui::Button("Reload effects")) { editor.ReloadLucianSettings(error); editor.SetMessage(error); }
                ImGui::TextUnformatted((editor.IsLucianModified()) ? "Unsaved Lucian effect changes" : "Lucian effects saved");
                if (ImGui::Button("Edit actions / animations")) ImGui_LucianAnimationEditor::Open();
            }
        }
        else ImGui::TextWrapped("This object is not present in the running world. Its authored configuration is preserved.");
    }

    void DrawArea(SceneEditor& editor)
    {
        const SceneDefinition& definition = editor.GetDefinition();
        const std::string id = editor.GetSelection().Id;
        const auto found = std::find_if(definition.StageAreas.begin(), definition.StageAreas.end(),
            [&id](const StageAreaDefinition& area) { return area.Id == id; });
        if (found == definition.StageAreas.end()) return;
        StageAreaDefinition area = *found;
        std::string error;
        if (ImGui::Button("Duplicate")) { editor.DuplicateArea(id, error); editor.SetMessage(error); return; }
        ImGui::SameLine();
        if (ImGui::Button("Delete")) { editor.RemoveArea(id, error); editor.SetMessage(error); return; }
        ImGui::Checkbox("Show area bounds", &s_ShowAreaBounds);
        bool changed = ImGui::DragFloat3("Bounds min", &area.Bounds.Min.x, 0.05f);
        changed |= ImGui::DragFloat3("Bounds max", &area.Bounds.Max.x, 0.05f);
        changed |= ImGui::InputInt("Priority", &area.Priority);
        ImGui::TextDisabled("Highest priority wins; later areas win ties.");
        changed |= SelectProfile("Camera profile", definition.CameraProfiles, area.CameraProfileId, true);
        changed |= SelectProfile("Lighting profile", definition.LightingProfiles, area.LightingProfileId, true);
        changed |= DrawMovement(area.MovementSettings);
        if (changed) { editor.UpdateArea(area, error); editor.SetMessage(error); }
        if (ImGui::Button("Edit camera profile")) editor.Select(Kind::CameraProfile,
            (area.CameraProfileId.empty()) ? definition.DefaultCameraProfileId : area.CameraProfileId);
        ImGui::SameLine();
        if (ImGui::Button("Edit lighting profile")) editor.Select(Kind::LightingProfile,
            (area.LightingProfileId.empty()) ? definition.DefaultLightingProfileId : area.LightingProfileId);
    }

    void DrawStage(SceneEditor& editor)
    {
        SceneDefinition definition = editor.GetDefinition();
        bool changed = EditText("Stage name", definition.Name);
        changed |= SelectProfile("Default camera", definition.CameraProfiles, definition.DefaultCameraProfileId, false);
        changed |= SelectProfile("Default lighting", definition.LightingProfiles, definition.DefaultLightingProfileId, false);
        changed |= ImGui::DragFloat3("Initial camera position", &definition.CameraPosition.x, 0.05f);
        changed |= ImGui::DragFloat3("Initial camera target", &definition.CameraTarget.x, 0.05f);
        changed |= ImGui::DragFloat("Near clip", &definition.NearPlane, 0.01f, 0.001f, definition.FarPlane);
        changed |= ImGui::DragFloat("Far clip", &definition.FarPlane, 1.0f, definition.NearPlane, 1000000.0f);
        ImGui::SeparatorText("Default movement");
        changed |= DrawMovement(definition.DefaultMovementSettings);
        if (changed) { std::string error; editor.SetDefinition(definition, true, error); editor.SetMessage(error); }
    }

    void DrawProfile(SceneEditor& editor, bool camera)
    {
        SceneDefinition definition = editor.GetDefinition();
        const std::string id = editor.GetSelection().Id;
        ImGui::Text("%s profile: %s", (camera) ? "Camera" : "Lighting", id.c_str());
        ImGui::TextWrapped("Shared by referencing areas. Changes to the active profile appear immediately.");
        bool changed = false;
        if (camera)
        {
            const auto found = definition.CameraProfiles.find(id);
            if (found == definition.CameraProfiles.end()) return;
            changed = ImGui_AreaSettings::DrawCamera(found->second);
            if (ImGui::Button("Reset camera settings")) { found->second = AreaCameraSettings{}; changed = true; }
        }
        else
        {
            const auto found = definition.LightingProfiles.find(id);
            if (found == definition.LightingProfiles.end()) return;
            changed = ImGui_AreaSettings::DrawLighting(found->second);
            if (ImGui::Button("Reset lighting settings")) { found->second = AreaLightingSettings{}; changed = true; }
        }
        if (changed) { std::string error; editor.SetDefinition(definition, true, error); editor.SetMessage(error); }
    }

    // Area の範囲と選択物件の Collider をゲーム画面へ重ねて描く。
    void DrawOverlay(const SceneEditor& editor, const SceneDefinitionApplier& definitionApplier, const Camera& camera, float width, float height)
    {
        if (width <= 0.0f || height <= 0.0f) return;
        const Matrix projection = camera.GetViewMatrix() * camera.GetProjectionMatrix(width / height);
        const ImVec2 origin = ImGui::GetMainViewport()->Pos;
        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        const auto lines = [&](const Collider& collider, ImU32 color)
        {
            for (const CollisionDebugLine& line : CollisionDebugDrawer::BuildLines(collider))
            {
                Vector2 start, end;
                if (CollisionDebugDrawer::ProjectLine(line, projection, width, height, start, end))
                    drawList->AddLine({origin.x + start.x, origin.y + start.y}, {origin.x + end.x, origin.y + end.y}, color, 2.0f);
            }
        };
        const EditorSelection& selected = editor.GetSelection();
        if (s_ShowAreaBounds)
        {
            for (const StageAreaDefinition& area : editor.GetDefinition().StageAreas)
            {
                Collider collider;
                collider.type = ColliderType::AABB;
                collider.aabb = area.Bounds;
                lines(collider, (selected.Type == Kind::Area && selected.Id == area.Id) ? IM_COL32(255, 210, 40, 255) : IM_COL32(60, 190, 255, 160));
            }
        }
        if (selected.Type == Kind::Object)
            if (const std::shared_ptr<ObjectBase> object = definitionApplier.FindObject(selected.Id))
                for (const Collider& collider : object->GetColliders()) lines(collider, IM_COL32(255, 210, 40, 255));
    }
}

void ImGui_SceneEditor::Draw(SceneEditor& editor, Game& game, const Camera& camera, float width, float height, bool visible)
{
    std::uint64_t characterId = 0;
    if (visible)
    {
        bool& contents = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Stage);
        if (contents)
        {
            if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Stage), &contents)) DrawContents(editor);
            ImGui::End();
        }
        bool& rendering = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Rendering);
        if (rendering)
        {
            if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Rendering), &rendering))
            {
                ImGui::PushItemWidth(-150.0f);
                DrawRendering(editor, game);
                ImGui::TextWrapped("%s", editor.GetMessage().c_str());
                ImGui::PopItemWidth();
            }
            ImGui::End();
        }
        bool& inspector = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Inspector);
        if (inspector)
        {
            if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Inspector), &inspector))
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
                else ImGui::TextDisabled("Open a stage from Scene Contents.");
                ImGui::PopItemWidth();
            }
            ImGui::End();
        }
        if (editor.HasDefinition()) DrawOverlay(editor, game.GetSceneDefinitionApplier(), camera, width, height);
        if (editor.GetSelection().Type == Kind::Object)
        {
            const std::shared_ptr<ObjectBase> object = game.GetSceneDefinitionApplier().FindObject(editor.GetSelection().Id);
            if (object && dynamic_cast<LucianCharacter*>(object.get())) characterId = object->GetId();
        }
    }
    ImGui_LucianAnimationEditor::Draw(characterId, editor, visible);
}
