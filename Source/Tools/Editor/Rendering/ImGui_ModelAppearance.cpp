#include "Tools/Editor/Rendering/ImGui_ModelAppearance.h"

#include <imgui.h>

#include "Graphics/Material/OutlineSettings.h"

#include "Scene/Definition/SceneDefinition.h"

bool ImGui_ModelAppearance::Draw(SceneObjectAppearanceSettings& appearance)
{
    ImGui::SeparatorText("Appearance");
    // 共有モデルの既定材質ではなく、このオブジェクトの色だけを編集する。
    return ImGui::ColorEdit4(
        "Tint (linear)",
        &appearance.Tint.x,
        ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
}

bool ImGui_ModelAppearance::DrawOutline(OutlineSettings& outline)
{
    bool isChanged = ImGui::Checkbox("Outline enabled", &outline.IsEnabled);
    if (outline.IsEnabled)
    {
        isChanged |= ImGui::ColorEdit4("Outline color (linear)", &outline.Color.x);
        isChanged |= ImGui::DragFloat(
            "Near distance",
            &outline.NearDistance,
            0.1f,
            0.0f,
            outline.FarDistance,
            "%.2f world units",
            ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat(
            "Far distance",
            &outline.FarDistance,
            0.1f,
            outline.NearDistance,
            1000.0f,
            "%.2f world units",
            ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat(
            "Near expansion",
            &outline.NearExpansion,
            0.0005f,
            0.0f,
            1.0f,
            "%.4f world units",
            ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat(
            "Far expansion",
            &outline.FarExpansion,
            0.0005f,
            0.0f,
            1.0f,
            "%.4f world units",
            ImGuiSliderFlags_AlwaysClamp);
    }
    return isChanged;
}
