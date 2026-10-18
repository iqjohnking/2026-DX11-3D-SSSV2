#include "ImGui_AreaSettings.h"

#include <imgui.h>

namespace
{
    bool DrawToon(const char* label, ToonAreaSettings& settings, float maxSmoothness)
    {
        if (!ImGui::TreeNode(label)) return false;
        bool changed = ImGui::ColorEdit3("Shadow color (linear)", &settings.ShadowColor.x,
            ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
        changed |= ImGui::SliderFloat("Threshold", &settings.ShadowThreshold, 0.0f, 1.0f);
        changed |= ImGui::SliderFloat("Smoothness", &settings.ShadowSmoothness, 0.0f, maxSmoothness);
        changed |= ImGui::SliderFloat("Minimum light", &settings.MinLight, 0.0f, 1.0f);
        ImGui::TreePop();
        return changed;
    }
}

bool ImGui_AreaSettings::DrawLighting(AreaLightingSettings& settings)
{
    DirectionalLightSettings& light = settings.Directional;
    bool changed = ImGui::ColorEdit3("Ambient (linear)", &light.Ambient.x,
        ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    changed |= ImGui::ColorEdit3("Diffuse (linear)", &light.Diffuse.x,
        ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    changed |= ImGui::DragFloat3("Light direction", &light.Direction.x, 0.01f);
    ImGui::TextDisabled("Direction must be non-zero. Invalid changes keep the previous values.");
    changed |= DrawToon("Body Toon", settings.Toon.BodyToon, 0.5f);
    changed |= DrawToon("Face Toon", settings.Toon.FaceToon, 0.001f);
    changed |= ImGui::SliderFloat("Mask threshold", &settings.Toon.MaskThreshold, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Mask smoothness", &settings.Toon.MaskSmoothness, 0.0f, 0.5f);
    bool showMask = settings.Toon.ShowAreaMask > 0.5f;
    if (ImGui::Checkbox("Show area mask", &showMask))
    {
        settings.Toon.ShowAreaMask = (showMask) ? 1.0f : 0.0f;
        changed = true;
    }
    return changed;
}

bool ImGui_AreaSettings::DrawCamera(AreaCameraSettings& settings)
{
    auto mode = static_cast<int>(settings.Mode);
    bool changed = ImGui::Combo("Camera mode", &mode, "Orbit\0FixedAngle\0");
    if (changed) settings.Mode = static_cast<AreaCameraMode>(mode);
    auto input = static_cast<int>(settings.InputMode);
    if (ImGui::Combo("Input mode", &input, "Orbit\0LookAhead\0None\0"))
    {
        settings.InputMode = static_cast<AreaCameraInputMode>(input);
        changed = true;
    }
    changed |= ImGui::DragFloat("FOV (deg)", &settings.FieldOfViewDegrees, 0.1f, 1.0f, 179.0f);
    changed |= ImGui::DragFloat("Yaw (deg)", &settings.YawDegrees, 0.25f);
    changed |= ImGui::DragFloat("Pitch (deg)", &settings.PitchDegrees, 0.25f, -88.0f, 88.0f);
    changed |= ImGui::DragFloat("Angle smooth speed", &settings.AngleSmoothSpeed, 0.1f, 0.0f, 1000.0f);
    changed |= ImGui::DragFloat("FOV smooth speed", &settings.FieldOfViewSmoothSpeed, 0.1f, 0.0f, 1000.0f);
    if (ImGui::TreeNode("Orbit input"))
    {
        GameplayCameraControllerSettings& controller = settings.Controller;
        changed |= ImGui::DragFloat("Yaw speed", &controller.YawSpeedDegrees, 1.0f, 0.0f, 1000.0f);
        changed |= ImGui::DragFloat("Pitch speed", &controller.PitchSpeedDegrees, 1.0f, 0.0f, 1000.0f);
        changed |= ImGui::DragFloat("Mouse radians/pixel", &controller.MouseRadiansPerPixel, 0.0001f, 0.0f, 1.0f, "%.4f");
        changed |= ImGui::DragFloat("Min pitch", &controller.MinPitchDegrees, 0.25f, -88.0f, 88.0f);
        changed |= ImGui::DragFloat("Max pitch", &controller.MaxPitchDegrees, 0.25f, -88.0f, 88.0f);
        changed |= ImGui::DragFloat("Initial pitch", &controller.InitialPitchDegrees, 0.25f, -88.0f, 88.0f);
        changed |= ImGui::Checkbox("Invert X", &controller.InvertX);
        changed |= ImGui::Checkbox("Invert Y", &controller.InvertY);
        changed |= ImGui::DragFloat3("Look-at offset", &controller.LookAtOffset.x, 0.01f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Camera Arm"))
    {
        CameraArmSettings& arm = settings.Arm;
        changed |= ImGui::DragFloat("Arm length", &arm.ArmLength, 0.05f, 0.01f, 10000.0f);
        changed |= ImGui::DragFloat3("Target offset (world)", &arm.TargetOffset.x, 0.01f);
        changed |= ImGui::DragFloat3("Socket offset (yaw local)", &arm.SocketOffset.x, 0.01f);
        changed |= ImGui::DragFloat("Position lag", &arm.PositionLagSpeed, 0.1f, 0.0f, 1000.0f);
        changed |= ImGui::Checkbox("Collision enabled", &arm.CollisionEnabled);
        changed |= ImGui::DragFloat("Collision margin", &arm.CollisionMargin, 0.01f, 0.0f, 1000.0f);
        changed |= ImGui::DragFloat("Recover speed", &arm.RecoverSpeed, 0.1f, 0.0f, 1000.0f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Look ahead"))
    {
        auto space = static_cast<int>(settings.LookAheadSpace);
        if (ImGui::Combo("Space", &space, "CameraLocal\0WorldXZ\0"))
        {
            settings.LookAheadSpace = static_cast<AreaLookAheadSpace>(space);
            changed = true;
        }
        changed |= ImGui::DragFloat2("Max offset", &settings.LookAheadMaxOffset.x, 0.01f, 0.0f, 1000.0f);
        changed |= ImGui::DragFloat("Smooth speed", &settings.LookAheadSmoothSpeed, 0.1f, 0.0f, 1000.0f);
        ImGui::TreePop();
    }
    return changed;
}
