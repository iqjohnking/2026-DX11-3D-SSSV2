#include "ImGui_ShadowSettings.h"

#include <imgui.h>
#include "RenderingSettings.h"
#include "ShadowMapPass.h"

bool ImGui_ShadowSettings::Draw(ShadowMapPass& shadowPass, Renderer& renderer, std::string& message)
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
    if (shadowPass.GetPlayerQuality() != ShadowMapPass::kPlayerQualityAuthored)
        ImGui::TextDisabled("Player preference overrides Enabled/Quality at runtime.");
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
    if (changed && !shadowPass.SetSettings(renderer, settings))
    {
        message = "Cannot change shadow quality; previous resources preserved.";
        changed = false;
    }
    ImGui::Separator();
    // 保存済みの値へ戻す操作も、資料檔の再読込で行う。
    if (ImGui::Button("Reload saved shadow settings")) changed |= RenderingSettings::Load(shadowPass, renderer, message);
    ImGui::TextDisabled("%s", RenderingSettings::kPath);
    if (!message.empty()) ImGui::TextWrapped("%s", message.c_str());
    return changed;
}
