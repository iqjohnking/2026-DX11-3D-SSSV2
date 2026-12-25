#include "Tools/Editor/Rendering/ImGui_LucianRenderingSettings.h"

#include <algorithm>

#include <imgui.h>

#include "Object/Character/Lucian/Data/LucianRenderingSettings.h"

namespace
{
    bool DrawAlphaDither(AlphaDitherParams& params)
    {
        using AlphaDitherLimits::kMaxFarDistance;
        using AlphaDitherLimits::kMaxNearDistance;
        bool isChanged = ImGui::DragFloat(
            "Near fade end",
            &params.NearFadeEnd,
            0.05f,
            0.0f,
            params.NearFadeStart,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        params.NearFadeEnd = std::clamp(params.NearFadeEnd, 0.0f, params.NearFadeStart);
        isChanged |= ImGui::DragFloat(
            "Near fade start",
            &params.NearFadeStart,
            0.05f,
            params.NearFadeEnd,
            kMaxNearDistance,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        params.NearFadeStart = std::clamp(params.NearFadeStart, params.NearFadeEnd, kMaxNearDistance);
        isChanged |= ImGui::DragFloat(
            "Far fade start",
            &params.FarFadeStart,
            0.25f,
            0.0f,
            params.FarFadeEnd,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        params.FarFadeStart = std::clamp(params.FarFadeStart, 0.0f, params.FarFadeEnd);
        isChanged |= ImGui::DragFloat(
            "Far fade end",
            &params.FarFadeEnd,
            0.25f,
            params.FarFadeStart,
            kMaxFarDistance,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        params.FarFadeEnd = std::clamp(params.FarFadeEnd, params.FarFadeStart, kMaxFarDistance);
        isChanged |= ImGui::SliderFloat("Dither pattern size", &params.DitherPatternSize, 1.0f, 32.0f, "%.1f");
        return isChanged;
    }

}

bool ImGui_LucianRenderingSettings::Draw(LucianRenderingSettings& settings)
{
    bool isChanged = ImGui::Checkbox("Use Face SDF", &settings.IsFaceSDFEnabled);
    isChanged |= ImGui::Checkbox("Face receives cast shadows", &settings.IsFaceCastShadowEnabled);
    isChanged |= ImGui::SliderFloat("Face shadow sample offset", &settings.FaceShadowSampleOffset, 0.0f, 2.0f, "%.3f",
        ImGuiSliderFlags_AlwaysClamp);
    ImGui::TextDisabled("Samples one point from Head toward the light; place it outside the hair.");
    isChanged |= ImGui::SliderFloat("Face outline width", &settings.FaceOutlineScale, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip("Chin line width. 1 = same as the body, 0 = no line. Needs Face SDF.");
    isChanged |= DrawAlphaDither(settings.AlphaDither);
    ImGui::TextDisabled("The sword and drone use the same distance fade as Lucian.");
    return isChanged;
}
