#include "Tools/Debug/ImGui_CameraDebug.h"

#include <imgui.h>

#include "Camera/CameraManager.h"
#include "Camera/FreeCameraController.h"
#include "Core/Game.h"

#include "Scene/Scenes/GameScene.h"

#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_ToolLayout.h"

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
        bool isPoseChanged = ImGui::DragFloat3("Position", &position.x, 0.05f);
        if (ImGui::DragFloat2("Yaw / pitch", angles, 0.25f))
        {
            isPoseChanged |= controller.SetAngles(angles[0], angles[1]);
        }
        if (isPoseChanged)
        {
            camera.SetView(position, position + controller.GetViewDirection());
        }
        ImGui::TextDisabled("Angles in degrees; positive pitch looks up.");

        bool isChanged = ImGui::DragFloat("Move speed", &settings.MoveSpeed, 0.1f, 0.0f, 100.0f);
        isChanged |= ImGui::DragFloat("Vertical speed", &settings.VerticalSpeed, 0.1f, 0.0f, 100.0f);
        float mouseDegrees = DirectX::XMConvertToDegrees(settings.MouseRadiansPerPixel);
        if (ImGui::DragFloat("Mouse deg/pixel", &mouseDegrees, 0.001f, 0.0f, 2.0f))
        {
            settings.MouseRadiansPerPixel = DirectX::XMConvertToRadians(mouseDegrees);
            isChanged = true;
        }
        float gamepadDegrees = DirectX::XMConvertToDegrees(settings.GamepadRadiansPerSecond);
        if (ImGui::DragFloat("Pad deg/sec", &gamepadDegrees, 0.5f, 0.0f, 720.0f))
        {
            settings.GamepadRadiansPerSecond = DirectX::XMConvertToRadians(gamepadDegrees);
            isChanged = true;
        }
        isChanged |= ImGui::DragFloat("Min pitch", &settings.MinPitchDegrees, 0.25f, -88.9f, 88.9f);
        isChanged |= ImGui::DragFloat("Max pitch", &settings.MaxPitchDegrees, 0.25f, -88.9f, 88.9f);
        isChanged |= ImGui::Checkbox("Invert X", &settings.IsXInverted);
        isChanged |= ImGui::Checkbox("Invert Y", &settings.IsYInverted);
        isChanged |= ImGui::Checkbox("Gamepad enabled", &settings.IsGamepadEnabled);
        if (isChanged && !controller.SetSettings(settings))
        {
            ImGui::TextDisabled("Invalid controller values; previous values retained.");
        }
        if (ImGui::Button("Reset free settings"))
        {
            controller.SetSettings(FreeCameraControllerSettings{});
        }
    }
}

void ImGui_CameraDebug::Draw(CameraManager* manager, SceneBase* scene, SceneEditor& editor)
{
    bool& isOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Camera);
    if (!isOpen) return;

    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Camera), &isOpen))
    {
        if (!manager)
        {
            ImGui::TextDisabled("No active scene.");
        }
        else
        {
            Camera& camera = manager->GetCamera();
            const Vector3& position = camera.GetPosition();
            const Vector3& target = camera.GetTarget();
            ImGui::Text("Position: %.2f, %.2f, %.2f", position.x, position.y, position.z);
            ImGui::Text("Target: %.2f, %.2f, %.2f", target.x, target.y, target.z);
            ImGui::Text("FOV: %.2f | Clip: %.3f / %.1f", DirectX::XMConvertToDegrees(camera.GetFieldOfView()), camera.GetNearPlane(), camera.GetFarPlane());
            if (const GameScene* gameScene = dynamic_cast<const GameScene*>(scene))
            {
                const StageAreaDefinition* area = gameScene->GetCurrentArea();
                const std::string& cameraId = (area && !area->CameraProfileId.empty()) ? area->CameraProfileId : gameScene->GetDefinition().DefaultCameraProfileId;
                ImGui::Text("Camera profile: %s", cameraId.c_str());
                if (ImGui::Button("Edit this camera profile"))
                {
                    editor.Select(EditorSelection::Kind::CameraProfile, cameraId);
                }
            }
            if (ImGui::Button("Edit hit shake / occlusion fade"))
            {
                editor.Select(EditorSelection::Kind::GameplayCamera);
            }
            if (FreeCameraController* controller = dynamic_cast<FreeCameraController*>(manager->GetCameraController()))
            {
                DrawFree(*controller, camera);
            }
        }
    }
    ImGui::End();
}
