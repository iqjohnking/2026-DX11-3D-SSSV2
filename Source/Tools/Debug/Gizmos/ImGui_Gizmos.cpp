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
            "Colliders", "Triggers", "Foot IK Visualization", "Area bounds", "Selection highlight outside F1", "Model normals",
            "Sand footprint bounds", "Player", "Enemies", "Ground (heavy)", "Stage (platforms, buildings)", "Bullets", "Other objects"
        };
        for (std::size_t index = 0; index < labels.size(); ++index)
        {
            const GizmoCategory category = static_cast<GizmoCategory>(index);
            if (category == GizmoCategory::Player)
            {
                ImGui::SeparatorText("Collider / Trigger owners");
            }
            bool isSelected = debug.IsGizmoSelected(category);
            if (ImGui::Checkbox(labels[index], &isSelected))
            {
                debug.SetGizmoSelected(category, isSelected);
            }
            if (category == GizmoCategory::Selection)
            {
                ImGui::SetItemTooltip("In F1 edit mode, the selection is always highlighted when F2 is on.");
            }
        }
        // 色は DebugManager の GetColliderGizmoColor と同じ。無効な判定は薄く表示される。
        ImGui::TextColored(ImVec4(0.0f, 1.0f, 0.4f, 1.0f), "Body: character push");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.31f, 0.67f, 1.0f, 1.0f), "Hurt: takes hits");
        ImGui::TextColored(ImVec4(1.0f, 0.27f, 0.27f, 1.0f), "Attack: deals hits");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.67f, 0.67f, 0.67f, 1.0f), "Stage");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.86f, 0.0f, 1.0f), "Trigger");
        ImGui::TextDisabled("Faint lines = disabled right now");
        if (debug.IsGizmoSelected(GizmoCategory::Normals))
        {
            float length = debug.GetNormalDebugLength();
            if (ImGui::SliderFloat("Normal length", &length, 0.005f, 0.2f, "%.3f"))
            {
                debug.SetNormalDebugLength(length);
            }
        }
        ImGui::TextWrapped("Lines show through objects. Model normals use scene depth.");
    }
    ImGui::End();
}
