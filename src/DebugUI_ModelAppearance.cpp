#include "DebugUI_ModelAppearance.h"

#include <imgui.h>

#include "ModelAppearance.h"

void DebugUI_ModelAppearance::Draw(ModelAppearance& appearance)
{
    ImGui::SeparatorText("Appearance");
    // 共有モデルの既定材質ではなく、この物件の色だけを編集する。
    ImGui::ColorEdit4(
        "Tint (linear)",
        &appearance.Parameters.Tint.x,
        ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::ColorEdit3(
        "Flash (linear)",
        &appearance.Parameters.Flash.x,
        ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::SliderFloat("Flash intensity", &appearance.Parameters.Flash.w, 0.0f, 1.0f);

    ImGui::SeparatorText("Outline");
    ImGui::Checkbox("Outline enabled", &appearance.Outline.Enabled);
    if (appearance.Outline.Enabled)
    {
        OutlineSettings& outline = appearance.Outline;
        ImGui::ColorEdit4("Outline color (linear)", &outline.Color.x);
        ImGui::DragFloat(
            "Near distance",
            &outline.NearDistance,
            0.1f,
            0.0f,
            outline.FarDistance,
            "%.2f world units",
            ImGuiSliderFlags_AlwaysClamp);
        ImGui::DragFloat(
            "Far distance",
            &outline.FarDistance,
            0.1f,
            outline.NearDistance,
            1000.0f,
            "%.2f world units",
            ImGuiSliderFlags_AlwaysClamp);
        ImGui::DragFloat(
            "Near expansion",
            &outline.NearExpansion,
            0.0005f,
            0.0f,
            1.0f,
            "%.4f world units",
            ImGuiSliderFlags_AlwaysClamp);
        ImGui::DragFloat(
            "Far expansion",
            &outline.FarExpansion,
            0.0005f,
            0.0f,
            1.0f,
            "%.4f world units",
            ImGuiSliderFlags_AlwaysClamp);
    }
}
