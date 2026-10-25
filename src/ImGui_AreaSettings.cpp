#include "ImGui_AreaSettings.h"
#include "AreaSettings.h"
#include "AreaCameraSettings.h"

#include <algorithm>
#include <cmath>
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

    // 光の進む向きを方位角と仰角で編集する。XYZ と同じベクトルから毎回求めるため、どちらで編集しても連動する。
    bool DrawLightDirection(DirectX::SimpleMath::Vector4& direction)
    {
        // 真上・真下では方位角が決まらないため、仰角は少し手前で止める。
        constexpr float kMaxPitchDegrees = 89.9f;
        const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
        bool changed = false;
        if (std::isfinite(length) && length > 1.0e-6f)
        {
            float yaw = DirectX::XMConvertToDegrees(std::atan2(direction.x, direction.z));
            float pitch = DirectX::XMConvertToDegrees(std::asin(std::clamp(-direction.y / length, -1.0f, 1.0f)));
            bool angleChanged = ImGui::SliderFloat("Light yaw (deg)", &yaw, -180.0f, 180.0f, "%.1f");
            angleChanged |= ImGui::SliderFloat("Light pitch (deg)", &pitch, -kMaxPitchDegrees, kMaxPitchDegrees, "%.1f");
            if (angleChanged)
            {
                const float yawRadians = DirectX::XMConvertToRadians(yaw);
                const float pitchRadians = DirectX::XMConvertToRadians(std::clamp(pitch, -kMaxPitchDegrees, kMaxPitchDegrees));
                direction.x = std::cos(pitchRadians) * std::sin(yawRadians);
                direction.y = -std::sin(pitchRadians);
                direction.z = std::cos(pitchRadians) * std::cos(yawRadians);
                changed = true;
            }
            ImGui::TextDisabled("Yaw 0 = +Z, 90 = +X. Pitch + = light from above.");
        }
        changed |= ImGui::DragFloat3("Light direction (xyz)", &direction.x, 0.01f);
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
    changed |= DrawLightDirection(light.Direction);
    ImGui::TextDisabled("Direction must be non-zero. Invalid changes keep the previous values.");
    changed |= DrawToon("Body Toon", settings.Toon.BodyToon, 0.5f);
    changed |= DrawToon("Face Toon", settings.Toon.FaceToon, 0.001f);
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
        changed |= ImGui::DragFloat("Focus radius", &arm.FocusRadius, 0.05f, 0.0f, 10000.0f);
        if (arm.FocusRadius > 0.0f)
        {
            changed |= ImGui::SliderFloat("Focus centering", &arm.FocusCentering, 0.0f, 1.0f);
            ImGui::TextDisabled("Centering: 0 = hold within radius, 1 = immediate. Position lag affects orbit offset only.");
        }
        else ImGui::TextDisabled("Focus radius 0 uses the original position lag.");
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
