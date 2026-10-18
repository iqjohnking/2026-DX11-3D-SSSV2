#include "ImGui_Performance.h"
#include "ImGui_ToolLayout.h"

#include <imgui.h>

void ImGui_Performance::Draw(
    const FramePerformance& performance,
    float fps,
    DebugManager::ViewMode& viewMode,
    float& normalLength,
    UINT width,
    UINT height,
    const std::string& adapterName,
    bool canSaveSettings)
{
    bool& open = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Performance);
    if (!open) return;
    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Performance), &open))
    {
        ImGui::Text("FPS: %.1f", fps);
        ImGui::Text("Frame: %.3f ms", performance.FrameSeconds * 1000.0f);
        ImGui::Text("CPU update: %.3f ms", performance.UpdateMilliseconds);
        ImGui::Text("CPU render: %.3f ms", performance.RenderMilliseconds);
        ImGui::Text("Present / VSync: %.3f ms", performance.PresentMilliseconds);
        const char* viewModes[] = {"Off", "Colliders", "Normals"};
        auto mode = static_cast<int>(viewMode);
        if (ImGui::Combo("3D debug (F2)", &mode, viewModes, IM_ARRAYSIZE(viewModes)))
            viewMode = static_cast<DebugManager::ViewMode>(mode);
        if (viewMode == DebugManager::ViewMode::Colliders)
            ImGui::TextUnformatted("Green: collision    Yellow: trigger");
        if (viewMode == DebugManager::ViewMode::Normals)
            ImGui::SliderFloat("Normal length", &normalLength, 0.005f, 0.2f, "%.3f");
        ImGui::Separator();
        ImGui::Text("Window / back buffer: %u x %u", width, height);
        ImGui::TextWrapped("GPU: %s", adapterName.c_str());
        ImGui::TextWrapped("F1: camera    F2: debug view    F3: debug windows    F11: borderless");
        if (!canSaveSettings) ImGui::TextUnformatted("Settings error: original JSON file is preserved.");
    }
    ImGui::End();
}
