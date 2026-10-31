#include "Tools/Editor/Rendering/ImGui_PostProcessSettings.h"

#include <imgui.h>

#include "Graphics/Passes/PostProcess/PostProcessPipeline.h"

#include "Tools/Editor/Rendering/ImGui_ToneMappingSettings.h"

bool ImGui_PostProcessSettings::Draw(PostProcessPipeline& postProcess)
{
    bool isChanged = false;
    ImGui::SeparatorText("Bloom");
    BloomSettings bloom = postProcess.GetBloomPass().GetSettings();
    bool isBloomChanged = ImGui::Checkbox("Bloom enabled", &bloom.IsEnabled);
    isBloomChanged |= ImGui::SliderFloat("Brightness threshold", &bloom.Threshold, 0.0f, 16.0f, "%.3f");
    isBloomChanged |= ImGui::SliderFloat("Bloom intensity", &bloom.Intensity, 0.0f, 8.0f, "%.3f");
    isBloomChanged |= ImGui::SliderInt("Blur iterations", &bloom.BlurIterations, 1, 16);
    isBloomChanged |= ImGui::Checkbox("Extract by max RGB channel", &bloom.IsMaxChannelExtractionEnabled);
    ImGui::TextDisabled("Bright parts of the HDR scene. More iterations cost more GPU time.");
    if (isBloomChanged)
    {
        postProcess.GetBloomPass().SetSettings(bloom);
        isChanged = true;
    }
    ImGui::SeparatorText("Tone mapping");
    isChanged |= ImGui_ToneMappingSettings::Draw(postProcess.GetToneMappingPass());
    ImGui::SeparatorText("Color grading");
    ColorGradingSettings grading = postProcess.GetColorGradingPass().GetSettings();
    bool isGradingChanged = ImGui::Checkbox("Color grading enabled", &grading.IsEnabled);
    isGradingChanged |= ImGui::SliderFloat("Contrast", &grading.Contrast, 0.0f, 2.0f, "%.3f");
    isGradingChanged |= ImGui::SliderFloat("Saturation", &grading.Saturation, 0.0f, 2.0f, "%.3f");
    isGradingChanged |= ImGui::SliderFloat("Temperature", &grading.Temperature, -1.0f, 1.0f, "%.3f");
    if (isGradingChanged)
    {
        postProcess.GetColorGradingPass().SetSettings(grading);
        isChanged = true;
    }
    ImGui::SeparatorText("Anti-aliasing");
    FxaaSettings fxaa = postProcess.GetFxaaPass().GetSettings();
    if (ImGui::Checkbox("FXAA enabled", &fxaa.IsEnabled))
    {
        postProcess.GetFxaaPass().SetSettings(fxaa);
        isChanged = true;
    }
    return isChanged;
}
