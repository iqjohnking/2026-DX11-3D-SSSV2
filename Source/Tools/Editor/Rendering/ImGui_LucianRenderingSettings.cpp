#include "Tools/Editor/Rendering/ImGui_LucianRenderingSettings.h"

#include <string>

#include <imgui.h>

#include "Graphics/Settings/RenderingSettingsLoader.h"

namespace
{
    bool DrawAlphaDither(AlphaDitherParams& params)
    {
        bool isChanged = ImGui::DragFloat(
            "Near fade end",
            &params.NearFadeEnd,
            0.05f,
            0.0f,
            params.NearFadeStart,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat(
            "Near fade start",
            &params.NearFadeStart,
            0.05f,
            params.NearFadeEnd,
            100.0f,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat(
            "Far fade start",
            &params.FarFadeStart,
            0.25f,
            0.0f,
            params.FarFadeEnd,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat(
            "Far fade end",
            &params.FarFadeEnd,
            0.25f,
            params.FarFadeStart,
            1000.0f,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::SliderFloat("Dither pattern size", &params.DitherPatternSize, 1.0f, 32.0f, "%.1f");
        return isChanged;
    }


}

bool ImGui_LucianRenderingSettings::Draw(LucianRenderingSettings& settings)
{
    ImGui::SeparatorText("Lucian shared effects");
    ImGui::TextWrapped("Shared by Lucian instances in GAME. Saved to %s with Save Lucian effects.", RenderingSettingsLoader::kPath);
    bool isChanged = ImGui::Checkbox("Use Face SDF", &settings.IsFaceSDFEnabled);
    isChanged |= ImGui::Checkbox("Face receives cast shadows", &settings.IsFaceCastShadowEnabled);
    isChanged |= ImGui::SliderFloat("Face shadow sample offset", &settings.FaceShadowSampleOffset, 0.0f, 2.0f, "%.3f",
        ImGuiSliderFlags_AlwaysClamp);
    ImGui::TextDisabled("Samples one point from Head toward the light; place it outside the hair.");
    isChanged |= DrawAlphaDither(settings.AlphaDither);
    return isChanged;
}
