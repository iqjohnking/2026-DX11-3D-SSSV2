#include "DebugUI_Camera.h"

#include <imgui.h>
#include "CameraManager.h"
#include "GameplayCameraController.h"
#include "FreeCameraController.h"

using namespace DirectX::SimpleMath;

namespace
{
    void DrawArm(CameraArm& arm)
    {
        if (!ImGui::CollapsingHeader("Camera Arm", ImGuiTreeNodeFlags_DefaultOpen)) return;
        CameraArmSettings settings = arm.GetSettings();
        bool changed = ImGui::DragFloat("Arm length", &settings.ArmLength, 0.05f, 0.01f, 100.0f);
        changed |= ImGui::DragFloat3("Target offset", &settings.TargetOffset.x, 0.01f);
        ImGui::TextDisabled("Target offset: world-space arm origin.");
        changed |= ImGui::DragFloat3("Socket offset", &settings.SocketOffset.x, 0.01f);
        ImGui::TextDisabled("Socket offset: yaw-local; Y stays world up.");
        changed |= ImGui::DragFloat("Position lag", &settings.PositionLagSpeed, 0.1f, 0.0f, 100.0f);
        changed |= ImGui::Checkbox("Collision enabled", &settings.CollisionEnabled);
        changed |= ImGui::DragFloat("Collision margin", &settings.CollisionMargin, 0.01f, 0.0f, 5.0f);
        changed |= ImGui::DragFloat("Recover speed", &settings.RecoverSpeed, 0.1f, 0.0f, 100.0f);
        ImGui::TextDisabled("Lag/recover: 1/sec; 0 disables smoothing.");
        ImGui::TextDisabled("Obstacle query: stage segment.");
        if (changed && !arm.SetSettings(settings))
            ImGui::TextDisabled("Invalid arm values; previous values retained.");
        if (ImGui::Button("Reset arm settings"))
        {
            arm.SetSettings(CameraArmSettings{});
            arm.ResetState();
        }
        const Vector3& pivot = arm.GetPivot();
        const Vector3& desired = arm.GetDesiredPosition();
        ImGui::Text("Pivot: %.2f, %.2f, %.2f", pivot.x, pivot.y, pivot.z);
        ImGui::Text("Ideal: %.2f, %.2f, %.2f", desired.x, desired.y, desired.z);
        ImGui::Text("Actual pivot distance: %.3f", arm.GetActualLength());
        ImGui::Text("Obstructed: %s", arm.HasCollision() ? "yes" : "no");
    }

    void DrawGameplay(GameplayCameraController& controller)
    {
        if (ImGui::CollapsingHeader("Gameplay Controller", ImGuiTreeNodeFlags_DefaultOpen))
        {
            GameplayCameraControllerSettings settings = controller.GetSettings();
            float angles[] = {DirectX::XMConvertToDegrees(controller.GetYaw()),
                              DirectX::XMConvertToDegrees(controller.GetPitch())};
            if (ImGui::DragFloat2("Yaw / pitch", angles, 0.25f))
                controller.SetAngles(angles[0], angles[1]);
            ImGui::TextDisabled("Angles in degrees; positive pitch looks down.");
            bool changed = ImGui::DragFloat("Yaw speed", &settings.YawSpeedDegrees, 1.0f, 0.0f, 720.0f);
            changed |= ImGui::DragFloat("Pitch speed", &settings.PitchSpeedDegrees, 1.0f, 0.0f, 720.0f);
            float mouseDegrees = DirectX::XMConvertToDegrees(settings.MouseRadiansPerPixel);
            if (ImGui::DragFloat("Mouse deg/pixel", &mouseDegrees, 0.001f, 0.0f, 2.0f))
            {
                settings.MouseRadiansPerPixel = DirectX::XMConvertToRadians(mouseDegrees);
                changed = true;
            }
            changed |= ImGui::DragFloat("Min pitch", &settings.MinPitchDegrees, 0.25f, -88.9f, 88.9f);
            changed |= ImGui::DragFloat("Max pitch", &settings.MaxPitchDegrees, 0.25f, -88.9f, 88.9f);
            changed |= ImGui::DragFloat("Reset pitch", &settings.InitialPitchDegrees, 0.25f, -88.9f, 88.9f);
            changed |= ImGui::Checkbox("Invert X", &settings.InvertX);
            changed |= ImGui::Checkbox("Invert Y", &settings.InvertY);
            changed |= ImGui::DragFloat3("Look-at offset", &settings.LookAtOffset.x, 0.01f);
            ImGui::TextDisabled("Look-at offset: world-space aim point.");
            if (changed && !controller.SetSettings(settings))
                ImGui::TextDisabled("Invalid controller values; previous values retained.");
            if (ImGui::Button("Reset gameplay settings"))
                controller.SetSettings(GameplayCameraControllerSettings{});
            if (ImGui::Button("Reset behind player"))
                controller.ResetBehindTarget();
        }
        DrawArm(controller.GetArm());
    }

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

void DebugUI_Camera::Draw(CameraManager* manager)
{
    ImGui::SetNextWindowPos(ImVec2(940.0f, 12.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(330.0f, 650.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Camera (F3)", nullptr, ImGuiWindowFlags_NoSavedSettings))
    {
        if (!manager)
        {
            ImGui::TextDisabled("No active scene.");
        }
        else
        {
            ImGui::PushItemWidth(-135.0f);
            Camera& camera = manager->GetCamera();
            CameraControllerBase* controller = manager->GetCameraController();
            auto* gameplay = dynamic_cast<GameplayCameraController*>(controller);
            auto* free = dynamic_cast<FreeCameraController*>(controller);
            ImGui::Text("Controller: %s", gameplay ? "Gameplay" : free ? "Free / Debug" : "Fixed");
            const Vector3& position = camera.GetPosition();
            const Vector3& target = camera.GetTarget();
            ImGui::Text("Camera: %.2f, %.2f, %.2f", position.x, position.y, position.z);
            ImGui::Text("Look-at: %.2f, %.2f, %.2f", target.x, target.y, target.z);
            if (ImGui::CollapsingHeader("Camera Lens", ImGuiTreeNodeFlags_DefaultOpen))
            {
                float fov = DirectX::XMConvertToDegrees(camera.GetFieldOfView());
                float nearPlane = camera.GetNearPlane();
                float farPlane = camera.GetFarPlane();
                bool changed = ImGui::DragFloat("Vertical FOV", &fov, 0.1f, 1.0f, 179.0f, "%.1f deg");
                changed |= ImGui::DragFloat("Near clip", &nearPlane, 0.01f, 0.001f, farPlane - 0.001f);
                changed |= ImGui::DragFloat("Far clip", &farPlane, 1.0f, nearPlane + 0.001f, 100000.0f);
                if (changed && !camera.SetPerspective(DirectX::XMConvertToRadians(fov), nearPlane, farPlane))
                    ImGui::TextDisabled("Require: 0 < FOV < 180 and 0 < near < far.");
            }
            if (gameplay)
                DrawGameplay(*gameplay);
            else if (free)
                DrawFree(*free, camera);
            else
            {
                Vector3 editedPosition = position;
                Vector3 editedTarget = target;
                bool changed = ImGui::DragFloat3("Position", &editedPosition.x, 0.05f);
                changed |= ImGui::DragFloat3("Look-at", &editedTarget.x, 0.05f);
                if (changed && !camera.SetView(editedPosition, editedTarget))
                    ImGui::TextDisabled("Position and target must define a valid view.");
            }
            ImGui::TextDisabled("Runtime tuning; scene reload restores defaults.");
            ImGui::PopItemWidth();
        }
    }
    ImGui::End();
}
