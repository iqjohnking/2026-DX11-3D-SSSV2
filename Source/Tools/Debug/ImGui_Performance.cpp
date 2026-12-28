#include "Tools/Debug/ImGui_Performance.h"

#include <imgui.h>

#include "Input/InputManager.h"

#include "Tools/ImGui_ToolLayout.h"

void ImGui_Performance::Draw(
    const FramePerformance& performance,
    float fps,
    UINT width,
    UINT height,
    const std::string& adapterName,
    bool canSaveSettings)
{
    bool& isOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Performance);
    if (!isOpen) return;

    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Performance), &isOpen, ImGuiWindowFlags_HorizontalScrollbar))
    {
        ImGui::Text("FPS: %.1f", fps);
        ImGui::Text("Frame: %.3f ms", performance.FrameSeconds * 1000.0f);
        ImGui::Text("CPU update: %.3f ms", performance.UpdateMilliseconds);
        ImGui::Text("CPU render: %.3f ms", performance.RenderMilliseconds);
        ImGui::Text("Present: %.3f ms", performance.PresentMilliseconds);
        ImGui::Separator();
        ImGui::Text("Window / back buffer: %u x %u", width, height);
        ImGui::TextWrapped("GPU: %s", adapterName.c_str());
        ImGui::SeparatorText("Connected controllers");
        const std::shared_ptr<InputManager> input = InputManager::GetInstance();
        if (!input || input->GetControllers().empty())
        {
            ImGui::TextDisabled("No controller connected");
        }
        else
        {
            for (const InputManager::Controller& controller : input->GetControllers())
            {
                const std::string& displayName = controller.GetDisplayName();
                const char* name = displayName.empty() ? "Unnamed controller" : displayName.c_str();
                ImGui::TextWrapped("%s (VID: %04X, PID: %04X)", name,
                    static_cast<unsigned int>(controller.GetVendorId()), static_cast<unsigned int>(controller.GetProductId()));
                const ControllerInput& state = controller.GetInput();
                ImGui::Text("  Kind: 0x%08X  Gamepad: %s  Buttons: 0x%08X  LX: %.2f",
                    static_cast<unsigned int>(state.Kind), (state.Kind & InputAPI::GameInputKindGamepad) ? "yes" : "no",
                    static_cast<unsigned int>(state.Gamepad.buttons), state.Gamepad.leftThumbstickX);
            }
        }
        if (!canSaveSettings)
        {
            ImGui::TextUnformatted("Settings error: original JSON file is preserved.");
        }
    }
    ImGui::End();
}
