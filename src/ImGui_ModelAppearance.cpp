#include "ImGui_ModelAppearance.h"

#include <imgui.h>

#include "SceneDefinition.h"

bool ImGui_ModelAppearance::Draw(SceneObjectAppearanceSettings& appearance)
{
    ImGui::SeparatorText("Appearance");
    // 共有モデルの既定材質ではなく、この物件の色だけを編集する。
    bool changed = ImGui::ColorEdit4(
        "Tint (linear)",
        &appearance.Tint.x,
        ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::SeparatorText("Outline");
    changed |= ImGui::Checkbox("Outline enabled", &appearance.Outline.Enabled);
    if (appearance.Outline.Enabled)
    {
        OutlineSettings& outline = appearance.Outline;
        changed |= ImGui::ColorEdit4("Outline color (linear)", &outline.Color.x);
        changed |= ImGui::DragFloat(
            "Near distance",
            &outline.NearDistance,
            0.1f,
            0.0f,
            outline.FarDistance,
            "%.2f world units",
            ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat(
            "Far distance",
            &outline.FarDistance,
            0.1f,
            outline.NearDistance,
            1000.0f,
            "%.2f world units",
            ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat(
            "Near expansion",
            &outline.NearExpansion,
            0.0005f,
            0.0f,
            1.0f,
            "%.4f world units",
            ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat(
            "Far expansion",
            &outline.FarExpansion,
            0.0005f,
            0.0f,
            1.0f,
            "%.4f world units",
            ImGuiSliderFlags_AlwaysClamp);
    }
    return changed;
}
