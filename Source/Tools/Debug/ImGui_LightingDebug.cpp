#include "Tools/Debug/ImGui_LightingDebug.h"

#include <imgui.h>

#include "Scene/SceneBase.h"
#include "Scene/Scenes/GameScene.h"

#include "Tools/Editor/Scene/ImGui_SceneEditor.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_ToolLayout.h"

void ImGui_LightingDebug::Draw(SceneBase* scene, SceneEditor& editor)
{
    bool& isOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Lighting);
    if (!isOpen) return;

    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Lighting), &isOpen) && scene)
    {
        if (const GameScene* gameScene = dynamic_cast<const GameScene*>(scene))
        {
            const StageAreaDefinition* area = gameScene->GetCurrentArea();
            const SceneDefinition& definition = gameScene->GetDefinition();
            const std::string& lightingId = (area && !area->LightingProfileId.empty()) ? area->LightingProfileId : definition.DefaultLightingProfileId;
            const std::string& cameraId = (area && !area->CameraProfileId.empty()) ? area->CameraProfileId : definition.DefaultCameraProfileId;
            ImGui::Text("Active area: %s", (area) ? area->Id.c_str() : "Stage default");
            ImGui::Text("Lighting profile: %s / Camera profile: %s", lightingId.c_str(), cameraId.c_str());
            if (ImGui::Button("Edit this lighting profile"))
            {
                editor.Select(EditorSelection::Kind::LightingProfile, lightingId);
                ImGui_SceneEditor::FocusInspector();
            }
        }
        const DirectionalLightSettings& light = scene->GetDirectionalLight();
        ImGui::TextDisabled("Live values. Edit them in the Inspector.");
        ImGui::Text("Ambient: %.3f, %.3f, %.3f", light.Ambient.x, light.Ambient.y, light.Ambient.z);
        ImGui::Text("Diffuse: %.3f, %.3f, %.3f", light.Diffuse.x, light.Diffuse.y, light.Diffuse.z);
        ImGui::Text("Direction: %.3f, %.3f, %.3f", light.Direction.x, light.Direction.y, light.Direction.z);
        const ToonSettings& toon = scene->GetToonSettings();
        ImGui::Text("Body threshold: %.3f / smoothness: %.3f", toon.BodyToon.ShadowThreshold, toon.BodyToon.ShadowSmoothness);
        ImGui::Text("Face threshold: %.3f / smoothness: %.3f", toon.FaceToon.ShadowThreshold, toon.FaceToon.ShadowSmoothness);
    }
    ImGui::End();
}
