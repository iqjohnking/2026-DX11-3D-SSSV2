#include "Tools/Debug/Gizmos/ImGui_Gizmos.h"

#include <array>

#include <imgui.h>

#include "Tools/Debug/DebugManager.h"
#include "Tools/ImGui_ToolLayout.h"

void ImGui_Gizmos::Draw(DebugManager& debug)
{
    bool& isOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Gizmos);
    if (!isOpen) return;

    ImGui::SetNextWindowSize(ImVec2(340.0f, 310.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Gizmos), &isOpen))
    {
        bool isVisible = debug.IsGizmosVisible();
        if (ImGui::Checkbox("Show gizmos (F2)", &isVisible))
        {
            debug.SetGizmosVisible(isVisible);
        }
        ImGui::TextWrapped("F2 preserves category choices. F3 only hides tool windows.");
        ImGui::Separator();
        constexpr std::array<const char*, static_cast<std::size_t>(GizmoCategory::Count)> labels = {
            "Colliders", "Triggers", "Foot IK", "Area bounds", "Selection highlight", "Model normals"
        };
        for (std::size_t index = 0; index < labels.size(); ++index)
        {
            const GizmoCategory category = static_cast<GizmoCategory>(index);
            bool isSelected = debug.IsGizmoSelected(category);
            if (ImGui::Checkbox(labels[index], &isSelected))
            {
                debug.SetGizmoSelected(category, isSelected);
            }
        }
        if (debug.IsGizmoSelected(GizmoCategory::Normals))
        {
            float length = debug.GetNormalDebugLength();
            if (ImGui::SliderFloat("Normal length", &length, 0.005f, 0.2f, "%.3f"))
            {
                debug.SetNormalDebugLength(length);
            }
        }
        ImGui::TextWrapped("Green: collision | Yellow: trigger / selection | Blue: area");
        ImGui::TextWrapped("Lines show through objects. Model normals use scene depth.");
    }
    ImGui::End();
}
