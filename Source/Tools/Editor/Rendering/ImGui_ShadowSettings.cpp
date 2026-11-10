#include "Tools/Editor/Rendering/ImGui_ShadowSettings.h"

#include <imgui.h>

#include "Graphics/Passes/Shadow/ShadowMapPass.h"

bool ImGui_ShadowSettings::Draw(ShadowMapPass& shadowPass, Renderer& renderer, std::string& message)
{
    ShadowSettings settings = shadowPass.GetSettings();
    bool isChanged = ImGui::Checkbox("Enabled", &settings.IsEnabled);
    int quality = static_cast<int>(settings.Quality);
    const char* qualities[] = {"Performance (1024)", "Standard (2048)", "High (4096)"};
    if (ImGui::Combo("Quality", &quality, qualities, IM_ARRAYSIZE(qualities)))
    {
        settings.Quality = static_cast<ShadowQuality>(quality);
        isChanged = true;
    }
    if (shadowPass.GetPlayerQuality() != ShadowMapPass::kPlayerQualityAuthored)
    {
        // 上の二項目は保存する既定値。画面に出ているのは玩家の選択なので、変えても見た目は変わらない。
        const int playerQuality = shadowPass.GetPlayerQuality();
        ImGui::TextColored({1.0f, 0.75f, 0.25f, 1.0f}, "Enabled / Quality above are the saved defaults and are not shown now.");
        ImGui::TextColored({1.0f, 0.75f, 0.25f, 1.0f}, "Showing the pause menu choice: %s",
            (playerQuality == ShadowMapPass::kPlayerQualityOff) ? "Off" : qualities[playerQuality - 1]);
    }
    ImGui::Text(
        "CSM: %u cascades, %u x %u each",
        ShadowMapPass::kCascadeCount,
        shadowPass.GetResolution(),
        shadowPass.GetResolution());
    isChanged |= ImGui::SliderFloat("Strength", &settings.Strength, 0.0f, 1.0f);
    isChanged |= ImGui::SliderFloat("Normal offset", &settings.NormalOffsetScale, 0.0f, 10.0f);
    isChanged |= ImGui::SliderFloat("Depth bias", &settings.DepthBias, 0.0f, 0.01f, "%.5f");
    isChanged |= ImGui::SliderFloat("NdotL cutoff", &settings.ForcedShadowNdotLThreshold, -1.0f, 1.0f, "%.3f");
    ImGui::TextDisabled("NdotL < cutoff: shadow. -1 disables this rule.");
    isChanged |= ImGui::SliderInt("PCF radius", &settings.PcfRadius, 0, 3);
    isChanged |= ImGui::SliderFloat("Max distance", &settings.MaxDistance, 1.0f, 500.0f);
    isChanged |= ImGui::SliderFloat("First split", &settings.FirstSplitFraction, 0.001f, 0.998f);
    isChanged |= ImGui::SliderFloat("Second split", &settings.SecondSplitFraction, 0.002f, 0.999f);
    isChanged |= ImGui::SliderFloat("Cascade blend", &settings.CascadeBlendFraction, 0.0f, 0.5f);
    isChanged |= ImGui::SliderFloat("Caster margin", &settings.CasterMargin, 1.0f, 200.0f);
    if (isChanged && !shadowPass.SetSettings(renderer, settings))
    {
        message = "Cannot change shadow quality; previous resources preserved.";
        isChanged = false;
    }
    // 保存と再読込は SceneEditor が未保存状態と合わせて扱う。
    if (!message.empty())
    {
        ImGui::TextWrapped("%s", message.c_str());
    }
    return isChanged;
}
