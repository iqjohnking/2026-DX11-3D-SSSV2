#include "Tools/Editor/Scene/ImGui_AreaSettings.h"

#include <algorithm>
#include <cmath>

#include <imgui.h>

#include "Camera/AreaCameraSettings.h"

#include "Scene/Stage/Area/AreaSettings.h"

namespace
{
    bool DrawToon(const char* label, ToonAreaSettings& settings, float maxSmoothness)
    {
        if (!ImGui::TreeNode(label)) return false;

        bool isChanged = ImGui::ColorEdit3("Shadow color (linear)", &settings.ShadowColor.x,
            ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
        isChanged |= ImGui::SliderFloat("Threshold", &settings.ShadowThreshold, 0.0f, 1.0f);
        isChanged |= ImGui::SliderFloat("Smoothness", &settings.ShadowSmoothness, 0.0f, maxSmoothness);
        isChanged |= ImGui::SliderFloat("Minimum light", &settings.MinLight, 0.0f, 1.0f);
        ImGui::TreePop();
        return isChanged;
    }

    // 光の進む向きを方位角と仰角で編集する。XYZ と同じベクトルから毎回求めるため、どちらで編集しても連動する。
    bool DrawLightDirection(DirectX::SimpleMath::Vector4& direction)
    {
        // 真上・真下では方位角が決まらないため、仰角は少し手前で止める。
        constexpr float kMaxPitchDegrees = 89.9f;
        const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
        bool isChanged = false;
        if (std::isfinite(length) && length > 1.0e-6f)
        {
            float yaw = DirectX::XMConvertToDegrees(std::atan2(direction.x, direction.z));
            float pitch = DirectX::XMConvertToDegrees(std::asin(std::clamp(-direction.y / length, -1.0f, 1.0f)));
            bool isAngleChanged = ImGui::SliderFloat("Light yaw (deg)", &yaw, -180.0f, 180.0f, "%.1f");
            isAngleChanged |= ImGui::SliderFloat("Light pitch (deg)", &pitch, -kMaxPitchDegrees, kMaxPitchDegrees, "%.1f");
            if (isAngleChanged)
            {
                const float yawRadians = DirectX::XMConvertToRadians(yaw);
                const float pitchRadians = DirectX::XMConvertToRadians(std::clamp(pitch, -kMaxPitchDegrees, kMaxPitchDegrees));
                direction.x = std::cos(pitchRadians) * std::sin(yawRadians);
                direction.y = -std::sin(pitchRadians);
                direction.z = std::cos(pitchRadians) * std::cos(yawRadians);
                isChanged = true;
            }
            ImGui::TextDisabled("Yaw 0 = +Z, 90 = +X. Pitch + = light from above.");
        }
        isChanged |= ImGui::DragFloat3("Light direction (xyz)", &direction.x, 0.01f);
        return isChanged;
    }
}

bool ImGui_AreaSettings::DrawLighting(AreaLightingSettings& settings)
{
    DirectionalLightSettings& light = settings.Directional;
    bool isChanged = ImGui::ColorEdit3("Ambient (linear)", &light.Ambient.x,
        ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    isChanged |= ImGui::ColorEdit3("Diffuse (linear)", &light.Diffuse.x,
        ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    isChanged |= DrawLightDirection(light.Direction);
    ImGui::TextDisabled("Direction must be non-zero. Invalid changes keep the previous values.");
    isChanged |= DrawToon("Body Toon", settings.Toon.BodyToon, 0.5f);
    isChanged |= DrawToon("Face Toon", settings.Toon.FaceToon, 0.001f);
    ImGui::TextDisabled("With Face SDF on, the face uses Body Toon threshold and minimum light.");
    return isChanged;
}

bool ImGui_AreaSettings::DrawCamera(AreaCameraSettings& settings)
{
    int mode = static_cast<int>(settings.Mode);
    bool isChanged = ImGui::Combo("Camera mode", &mode, "Orbit\0FixedAngle\0");
    if (isChanged)
    {
        settings.Mode = static_cast<AreaCameraMode>(mode);
        if (settings.Mode != AreaCameraMode::FixedAngle)
        {
            settings.PositionYaw.reset();
        }
    }
    int input = static_cast<int>(settings.InputMode);
    if (ImGui::Combo("Input mode", &input, "Orbit\0LookAhead\0None\0"))
    {
        settings.InputMode = static_cast<AreaCameraInputMode>(input);
        isChanged = true;
    }
    // 今のモードで読まれない項目は反灰にする。値は保存されるので、モードを戻せばそのまま使える。
    const bool isFixedAngle = settings.Mode == AreaCameraMode::FixedAngle;
    const bool isOrbitInput = settings.InputMode == AreaCameraInputMode::Orbit;
    const bool isInputUnused = settings.InputMode == AreaCameraInputMode::None;
    GameplayCameraControllerSettings& controller = settings.Controller;
    SpringArmSettings& arm = settings.Arm;
    isChanged |= ImGui::DragFloat("FOV (deg)", &settings.FieldOfViewDegrees, 0.1f, 1.0f, 179.0f);
    isChanged |= ImGui::DragFloat("FOV smooth speed", &settings.FieldOfViewSmoothSpeed, 0.1f, 0.0f, 1000.0f);
    ImGui::BeginDisabled(!isFixedAngle);
    isChanged |= ImGui::DragFloat("Yaw (deg)", &settings.YawDegrees, 0.25f);
    ImGui::EndDisabled();
    if (isFixedAngle)
    {
        bool isPositionYawEnabled = settings.PositionYaw.has_value();
        if (ImGui::Checkbox("Yaw follows player position", &isPositionYawEnabled))
        {
            if (isPositionYawEnabled)
            {
                settings.PositionYaw = CameraPositionYawSettings{
                    {}, {1.0f, 0.0f, 0.0f}, settings.YawDegrees};
            }
            else
            {
                settings.PositionYaw.reset();
            }
            isChanged = true;
        }
        if (settings.PositionYaw)
        {
            CameraPositionYawSettings& yaw = *settings.PositionYaw;
            float start[] = {yaw.Start.x, yaw.Start.z};
            float end[] = {yaw.End.x, yaw.End.z};
            if (ImGui::DragFloat2("Yaw start (world XZ)", start, 0.05f))
            {
                yaw.Start = {start[0], 0.0f, start[1]};
                isChanged = true;
            }
            if (ImGui::DragFloat2("Yaw end (world XZ)", end, 0.05f))
            {
                yaw.End = {end[0], 0.0f, end[1]};
                isChanged = true;
            }
            isChanged |= ImGui::DragFloat("End yaw (deg)", &yaw.EndYawDegrees, 0.25f);
        }
    }
    ImGui::BeginDisabled(!isFixedAngle);
    isChanged |= ImGui::DragFloat("Pitch (deg)", &settings.PitchDegrees, 0.25f, -88.0f, 88.0f);
    ImGui::EndDisabled();
    ImGui::BeginDisabled(isFixedAngle);
    isChanged |= ImGui::DragFloat("Initial pitch", &controller.InitialPitchDegrees, 0.25f, -88.0f, 88.0f);
    isChanged |= ImGui::DragFloat("Min pitch", &controller.MinPitchDegrees, 0.25f, -88.0f, 88.0f);
    isChanged |= ImGui::DragFloat("Max pitch", &controller.MaxPitchDegrees, 0.25f, -88.0f, 88.0f);
    ImGui::EndDisabled();
    isChanged |= ImGui::DragFloat("Angle smooth speed", &settings.AngleSmoothSpeed, 0.1f, 0.0f, 1000.0f);
    // 支点・注視点・見上げは互いに影響するため、構図として一か所で調整する。
    if (ImGui::TreeNodeEx("Framing", ImGuiTreeNodeFlags_DefaultOpen))
    {
        isChanged |= ImGui::DragFloat("Arm length", &arm.ArmLength, 0.05f, 0.01f, 10000.0f);
        isChanged |= ImGui::DragFloat3("Target offset (world)", &arm.TargetOffset.x, 0.01f);
        isChanged |= ImGui::DragFloat3("Look-at offset", &controller.LookAtOffset.x, 0.01f);
        isChanged |= ImGui::DragFloat("View pitch offset (deg)", &controller.ViewPitchOffsetDegrees, 0.1f, -45.0f, 45.0f);
        ImGui::SetItemTooltip("Tilts the view up without moving the camera. Higher values place the player lower on screen.");
        isChanged |= ImGui::DragFloat3("Socket offset (yaw local)", &arm.SocketOffset.x, 0.01f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Input"))
    {
        ImGui::BeginDisabled(!isOrbitInput);
        isChanged |= ImGui::DragFloat("Yaw speed", &controller.YawSpeedDegrees, 1.0f, 0.0f, 1000.0f);
        isChanged |= ImGui::DragFloat("Pitch speed", &controller.PitchSpeedDegrees, 1.0f, 0.0f, 1000.0f);
        ImGui::EndDisabled();
        ImGui::BeginDisabled(isInputUnused);
        isChanged |= ImGui::DragFloat("Mouse radians/pixel", &controller.MouseRadiansPerPixel, 0.0001f, 0.0f, 1.0f, "%.4f");
        ImGui::EndDisabled();
        ImGui::BeginDisabled(!isOrbitInput);
        isChanged |= ImGui::DragFloat("Mouse turn ease-in (s)", &controller.MouseTurnEaseInSeconds, 0.005f, 0.0f, 1.0f, "%.3f");
        ImGui::SetItemTooltip("Time to reach full mouse speed from rest. 0 applies mouse input immediately.");
        ImGui::EndDisabled();
        ImGui::BeginDisabled(isFixedAngle);
        isChanged |= ImGui::DragFloat("Reset seconds", &controller.ResetSeconds, 0.01f, 0.0f, 10.0f);
        ImGui::SetItemTooltip("Time to ease the view back behind the player. 0 snaps instantly. Look input is locked meanwhile.");
        ImGui::EndDisabled();
        ImGui::BeginDisabled(isInputUnused);
        isChanged |= ImGui::Checkbox("Invert X", &controller.IsXInverted);
        isChanged |= ImGui::Checkbox("Invert Y", &controller.IsYInverted);
        ImGui::EndDisabled();
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Follow"))
    {
        isChanged |= ImGui::DragFloat("Position lag", &arm.PositionLagSpeed, 0.1f, 0.0f, 1000.0f);
        isChanged |= ImGui::DragFloat("Dead zone radius", &arm.DeadZoneRadius, 0.05f, 0.0f, 10000.0f);
        if (arm.DeadZoneRadius > 0.0f)
        {
            isChanged |= ImGui::SliderFloat("Focus centering", &arm.FocusCentering, 0.0f, 1.0f);
            ImGui::TextDisabled("Centering: 0 = hold within radius, 1 = immediate. Position lag affects orbit offset only.");
        }
        else
        {
            ImGui::TextDisabled("Dead zone radius 0 uses the original position lag.");
        }
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Wall collision"))
    {
        isChanged |= ImGui::Checkbox("Collision enabled", &arm.IsCollisionEnabled);
        isChanged |= ImGui::DragFloat("Collision margin", &arm.CollisionMargin, 0.01f, 0.0f, 1000.0f);
        isChanged |= ImGui::DragFloat("Recover speed", &arm.RecoverSpeed, 0.1f, 0.0f, 1000.0f);
        ImGui::TreePop();
    }
    if (ImGui::TreeNode("Look ahead"))
    {
        ImGui::BeginDisabled(settings.InputMode != AreaCameraInputMode::LookAhead);
        int space = static_cast<int>(settings.LookAheadSpace);
        if (ImGui::Combo("Space", &space, "CameraLocal\0WorldXZ\0"))
        {
            settings.LookAheadSpace = static_cast<AreaLookAheadSpace>(space);
            isChanged = true;
        }
        isChanged |= ImGui::DragFloat2("Max offset", &settings.LookAheadMaxOffset.x, 0.01f, 0.0f, 1000.0f);
        isChanged |= ImGui::DragFloat("Smooth speed", &settings.LookAheadSmoothSpeed, 0.1f, 0.0f, 1000.0f);
        ImGui::EndDisabled();
        ImGui::TreePop();
    }
    return isChanged;
}
