#include "ImGui_LucianRenderingSettings.h"

#include <string>
#include <imgui.h>
#include "RenderingSettings.h"

namespace
{
    bool DrawAlphaDither(AlphaDitherParams& params)
    {
        bool changed = ImGui::DragFloat(
            "Near fade end",
            &params.NearFadeEnd,
            0.05f,
            0.0f,
            params.NearFadeStart,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat(
            "Near fade start",
            &params.NearFadeStart,
            0.05f,
            params.NearFadeEnd,
            100.0f,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat(
            "Far fade start",
            &params.FarFadeStart,
            0.25f,
            0.0f,
            params.FarFadeEnd,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::DragFloat(
            "Far fade end",
            &params.FarFadeEnd,
            0.25f,
            params.FarFadeStart,
            1000.0f,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        changed |= ImGui::SliderFloat("Dither pattern size", &params.DitherPatternSize, 1.0f, 32.0f, "%.1f");
        return changed;
    }


}

bool ImGui_LucianRenderingSettings::Draw(LucianRenderingSettings& settings)
{
    ImGui::SeparatorText("Lucian shared effects");
    ImGui::TextWrapped("Shared by Lucian instances in GAME. Save in the scene toolbar keeps these settings.");
    bool changed = ImGui::Checkbox("Use Face SDF", &settings.FaceSDFEnabled);
    changed |= DrawAlphaDither(settings.AlphaDither);
    // 保存済みの値へ戻す。読めない場合は編集中の値を保持する。
    if (ImGui::Button("Reload saved effects"))
    {
        std::string message;
        LucianRenderingSettings saved;
        if (RenderingSettings::LoadLucianSettings(saved, message))
        {
            settings = saved;
            changed = true;
        }
    }
    return changed;
}
