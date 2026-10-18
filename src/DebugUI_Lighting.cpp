#include "DebugUI_Lighting.h"

#include <algorithm>
#include <cmath>
#include <string>

#include <imgui.h>

#include "RenderingSettings.h"
#include "SceneBase.h"

void DebugUI_Lighting::Draw(SceneBase* scene)
{
    ImGui::SetNextWindowPos(ImVec2(940.0f, 670.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(400.0f, 360.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Directional Light (F3)", nullptr, ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::End();
        return;
    }

    if (!scene)
    {
        ImGui::TextDisabled("No active scene.");
        ImGui::End();
        return;
    }

    DirectionalLightSettings& settings = scene->GetDirectionalLight();
    ImGui::ColorEdit3(
        "Ambient (linear)",
        &settings.Ambient.x,
        ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::ColorEdit3(
        "Diffuse (linear)",
        &settings.Diffuse.x,
        ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);

    DirectX::SimpleMath::Vector3 direction(
        settings.Direction.x,
        settings.Direction.y,
        settings.Direction.z);
    if (direction.LengthSquared() <= 1.0e-6f)
        direction = DirectX::SimpleMath::Vector3(0.0f, -1.0f, 0.0f);
    direction.Normalize();

    const float yawDegrees = DirectX::XMConvertToDegrees(std::atan2(direction.x, direction.z));
    const float pitchDegrees = DirectX::XMConvertToDegrees(
        std::asin(std::clamp(direction.y, -1.0f, 1.0f)));
    float directionAnglesDegrees[2] = {yawDegrees, pitchDegrees};
    if (ImGui::DragFloat2(
        "Direction Angle Yaw/Pitch",
        directionAnglesDegrees,
        0.5f,
        -180.0f,
        180.0f,
        "%.1f deg"))
    {
        directionAnglesDegrees[1] = std::clamp(directionAnglesDegrees[1], -89.0f, 89.0f);
        const float yawRadians = DirectX::XMConvertToRadians(directionAnglesDegrees[0]);
        const float pitchRadians = DirectX::XMConvertToRadians(directionAnglesDegrees[1]);
        direction.x = std::cos(pitchRadians) * std::sin(yawRadians);
        direction.y = std::sin(pitchRadians);
        direction.z = std::cos(pitchRadians) * std::cos(yawRadians);
        direction.Normalize();
        settings.Direction = {direction.x, direction.y, direction.z, 0.0f};
    }
    ImGui::Text(
        "Direction XYZ: %.2f, %.2f, %.2f",
        settings.Direction.x,
        settings.Direction.y,
        settings.Direction.z);

    static std::string message;
    if (ImGui::Button("Save Scene Settings"))
        RenderingSettings::SaveSceneSettings(*scene, message);
    ImGui::SameLine();
    if (ImGui::Button("Reload Saved"))
        RenderingSettings::LoadSceneSettings(*scene, message);
    if (ImGui::Button("Restore Light Defaults"))
    {
        settings = DirectionalLightSettings{};
        message = "Restored directional light defaults. Save to keep them.";
    }
    if (!message.empty())
        ImGui::TextWrapped("%s", message.c_str());
    ImGui::TextDisabled("config/rendering.json (next to executable)");

    ImGui::End();
}
