#include "ImGui_CameraDebug.h"

#include <imgui.h>
#include "ImGui_ToolLayout.h"
#include "CameraManager.h"
#include "FreeCameraController.h"

using namespace DirectX::SimpleMath;

namespace
{
    void DrawFree(FreeCameraController& controller, Camera& camera)
    {
        if (!ImGui::CollapsingHeader("Free / Debug Controller", ImGuiTreeNodeFlags_DefaultOpen)) return;
        FreeCameraControllerSettings settings = controller.GetSettings();
        Vector3 position = camera.GetPosition();
        float angles[] = {DirectX::XMConvertToDegrees(controller.GetYaw()),
                          DirectX::XMConvertToDegrees(controller.GetPitch())};
        bool poseChanged = ImGui::DragFloat3("Position", &position.x, 0.05f);
        if (ImGui::DragFloat2("Yaw / pitch", angles, 0.25f))
            poseChanged |= controller.SetAngles(angles[0], angles[1]);
        if (poseChanged)
            camera.SetView(position, position + controller.GetViewDirection());
        ImGui::TextDisabled("Angles in degrees; positive pitch looks up.");

        bool changed = ImGui::DragFloat("Move speed", &settings.MoveSpeed, 0.1f, 0.0f, 100.0f);
        changed |= ImGui::DragFloat("Vertical speed", &settings.VerticalSpeed, 0.1f, 0.0f, 100.0f);
        float mouseDegrees = DirectX::XMConvertToDegrees(settings.MouseRadiansPerPixel);
        if (ImGui::DragFloat("Mouse deg/pixel", &mouseDegrees, 0.001f, 0.0f, 2.0f))
        {
            settings.MouseRadiansPerPixel = DirectX::XMConvertToRadians(mouseDegrees);
            changed = true;
        }
        float gamepadDegrees = DirectX::XMConvertToDegrees(settings.GamepadRadiansPerSecond);
        if (ImGui::DragFloat("Pad deg/sec", &gamepadDegrees, 0.5f, 0.0f, 720.0f))
        {
            settings.GamepadRadiansPerSecond = DirectX::XMConvertToRadians(gamepadDegrees);
            changed = true;
        }
        changed |= ImGui::DragFloat("Min pitch", &settings.MinPitchDegrees, 0.25f, -88.9f, 88.9f);
        changed |= ImGui::DragFloat("Max pitch", &settings.MaxPitchDegrees, 0.25f, -88.9f, 88.9f);
        changed |= ImGui::Checkbox("Invert X", &settings.InvertX);
        changed |= ImGui::Checkbox("Invert Y", &settings.InvertY);
        changed |= ImGui::Checkbox("Gamepad enabled", &settings.GamepadEnabled);
        if (changed && !controller.SetSettings(settings))
            ImGui::TextDisabled("Invalid controller values; previous values retained.");
        if (ImGui::Button("Reset free settings"))
            controller.SetSettings(FreeCameraControllerSettings{});
    }
}

void ImGui_CameraDebug::Draw(CameraManager* manager)
{
    bool& open = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Camera);
    if (!open) return;
    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Camera), &open))
    {
        if (!manager) ImGui::TextDisabled("No active scene.");
        else
        {
            Camera& camera = manager->GetCamera();
            const Vector3& position = camera.GetPosition();
            const Vector3& target = camera.GetTarget();
            ImGui::Text("Position: %.2f, %.2f, %.2f", position.x, position.y, position.z);
            ImGui::Text("Target: %.2f, %.2f, %.2f", target.x, target.y, target.z);
            ImGui::Text("FOV: %.2f | Clip: %.3f / %.1f", DirectX::XMConvertToDegrees(camera.GetFieldOfView()), camera.GetNearPlane(), camera.GetFarPlane());
            ImGui::TextWrapped("Select a camera profile in Scene Contents to edit gameplay camera settings.");
            if (auto* controller = dynamic_cast<FreeCameraController*>(manager->GetCameraController())) DrawFree(*controller, camera);
        }
    }
    ImGui::End();
}
