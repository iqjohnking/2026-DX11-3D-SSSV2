#include "DebugUI_ShadowMapPass.h"

#include <imgui.h>
#include "RenderingSettings.h"
#include "ShadowMapPass.h"

void DebugUI_ShadowMapPass::Draw(ShadowMapPass& shadowPass, Renderer& renderer, std::string& message)
{
    ImGui::SetNextWindowPos(ImVec2(510.0f, 12.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(430.0f, 540.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Shadow (F3)", nullptr, ImGuiWindowFlags_NoSavedSettings))
    {
        ShadowSettings settings = shadowPass.GetSettings();
        bool changed = ImGui::Checkbox("Enabled", &settings.Enabled);
        auto quality = static_cast<int>(settings.Quality);
        const char* qualities[] = {"Performance (1024)", "Standard (2048)", "High (4096)"};
        if (ImGui::Combo("Quality", &quality, qualities, IM_ARRAYSIZE(qualities)))
        {
            settings.Quality = static_cast<ShadowQuality>(quality);
            changed = true;
        }
        ImGui::Text(
            "CSM: %u cascades, %u x %u each",
            ShadowMapPass::kCascadeCount,
            shadowPass.GetResolution(),
            shadowPass.GetResolution());
        changed |= ImGui::SliderFloat("Strength", &settings.Strength, 0.0f, 1.0f);
        changed |= ImGui::SliderFloat("Normal offset", &settings.NormalOffsetScale, 0.0f, 10.0f);
        changed |= ImGui::SliderFloat("Depth bias", &settings.DepthBias, 0.0f, 0.01f, "%.5f");
        changed |= ImGui::SliderFloat("NdotL cutoff", &settings.ForcedShadowNdotLThreshold, -1.0f, 1.0f, "%.3f");
        ImGui::TextDisabled("NdotL < cutoff: shadow. -1 disables this rule.");
        changed |= ImGui::SliderInt("PCF radius", &settings.PcfRadius, 0, 3);
        changed |= ImGui::SliderFloat("Max distance", &settings.MaxDistance, 1.0f, 500.0f);
        changed |= ImGui::SliderFloat("First split", &settings.FirstSplitFraction, 0.001f, 0.998f);
        changed |= ImGui::SliderFloat("Second split", &settings.SecondSplitFraction, 0.002f, 0.999f);
        changed |= ImGui::SliderFloat("Cascade blend", &settings.CascadeBlendFraction, 0.0f, 0.5f);
        changed |= ImGui::SliderFloat("Caster margin", &settings.CasterMargin, 1.0f, 200.0f);
        if (ImGui::Button("Reset Shadow Defaults"))
        {
            settings = ShadowSettings{};
            changed = true;
        }
        if (changed && !shadowPass.SetSettings(renderer, settings))
            message = "Cannot change shadow quality; previous resources preserved.";
        ImGui::Separator();
        if (ImGui::Button("Save")) RenderingSettings::Save(shadowPass, message);
        ImGui::SameLine();
        if (ImGui::Button("Reload")) RenderingSettings::Load(shadowPass, renderer, message);
        ImGui::TextDisabled("config/rendering.json (next to executable)");
        if (!message.empty()) ImGui::TextWrapped("%s", message.c_str());
    }
    ImGui::End();
}
