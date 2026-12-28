#include "Tools/Debug/ImGui_LightingDebug.h"

#include <algorithm>
#include <cmath>
#include <imgui.h>

#include "Scene/SceneBase.h"
#include "Scene/Scenes/GameScene.h"

#include "Tools/Editor/Scene/ImGui_SceneEditor.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_ToolLayout.h"

void ImGui_LightingDebug::Draw(SceneBase* scene, SceneEditor& editor)
{
    const GameScene* gameScene = dynamic_cast<const GameScene*>(scene);
    const StageAreaDefinition* area = gameScene ? gameScene->GetCurrentArea() : nullptr;
    bool& isEnvironmentOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Environment);
    if (isEnvironmentOpen)
    {
        if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Environment), &isEnvironmentOpen, ImGuiWindowFlags_HorizontalScrollbar) && scene)
        {
            if (gameScene)
            {
                const SceneDefinition& definition = gameScene->GetDefinition();
                const std::string& id = (area && !area->EnvironmentProfileId.empty()) ?
                    area->EnvironmentProfileId : definition.DefaultEnvironmentProfileId;
                ImGui::Text("Active area: %s", area ? area->Id.c_str() : "Stage default");
                ImGui::Text("Environment profile: %s", id.c_str());
                if (ImGui::Button("Edit environment profile"))
                {
                    editor.Select(EditorSelection::Kind::EnvironmentProfile, id, gameScene->GetWeather());
                    ImGui_SceneEditor::FocusInspector();
                }
                for (const StageWeatherType& type : kStageWeatherTypes)
                {
                    if (type.Type == gameScene->GetWeather())
                    {
                        ImGui::Text("Weather: %s", type.Label);
                    }
                }
                ImGui::Text("Wind: %.1f deg / %.2f", definition.Wind.DirectionDegrees, definition.Wind.Speed);
            }
            const EnvironmentData data = scene->GetEnvironment(1.0f - scene->GetDaylight());
            ImGui::Text("Skybox: %.0f%%", data.Sky.TextureMap ? data.Sky.Opacity * 100.0f : 0.0f);
            ImGui::Text("Distance fog strength: %.3f", data.Fog.Distance.Strength);
            ImGui::Text("Height fog density: %.4f", data.Fog.HeightFog.Density);
            ImGui::Text("Dust noise strength: %.3f", data.Fog.DustNoise.Strength);
        }
        ImGui::End();
    }

    bool& isOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Lighting);
    if (!isOpen) return;

    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Lighting), &isOpen, ImGuiWindowFlags_HorizontalScrollbar) && scene)
    {
        if (gameScene)
        {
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
        const float daylight = scene->GetDaylight();
        const float night = 1.0f - daylight;
        const DirectionalLightSettings light = scene->GetRenderLight(night, 1.0f);
        const float pitch = DirectX::XMConvertToDegrees(std::asin(std::clamp(-light.Direction.y, -1.0f, 1.0f)));
        ImGui::Text("Sun pitch: %.1f deg / Day %.1f%% / Night %.1f%%", pitch, daylight * 100.0f, night * 100.0f);
        ImGui::Text("Moonlight: %.3f, %.3f, %.3f", light.MoonColor.x * night, light.MoonColor.y * night, light.MoonColor.z * night);
        ImGui::Text("Ambient: %.3f, %.3f, %.3f", light.Ambient.x, light.Ambient.y, light.Ambient.z);
        ImGui::Text("Sunlight: %.3f, %.3f, %.3f", light.Diffuse.x * daylight, light.Diffuse.y * daylight, light.Diffuse.z * daylight);
        ImGui::Text("Direction: %.3f, %.3f, %.3f", light.Direction.x, light.Direction.y, light.Direction.z);
        const ToonSettings& toon = scene->GetToonSettings();
        ImGui::Text("Body threshold: %.3f / smoothness: %.3f", toon.BodyToon.ShadowThreshold, toon.BodyToon.ShadowSmoothness);
        ImGui::Text("Face threshold: %.3f / smoothness: %.3f", toon.FaceToon.ShadowThreshold, toon.FaceToon.ShadowSmoothness);
    }
    ImGui::End();
}
