#include "ImGui_PostProcessSettings.h"

#include <imgui.h>
#include "PostProcessPipeline.h"
#include "ImGui_ToneMappingSettings.h"

bool ImGui_PostProcessSettings::Draw(PostProcessPipeline& postProcess)
{
    bool changed = false;
    ImGui::SeparatorText("Bloom");
    BloomSettings bloom = postProcess.GetBloomPass().GetSettings();
    bool bloomChanged = ImGui::Checkbox("Bloom enabled", &bloom.Enabled);
    bloomChanged |= ImGui::SliderFloat("Brightness threshold", &bloom.Threshold, 0.0f, 16.0f, "%.3f");
    bloomChanged |= ImGui::SliderFloat("Bloom intensity", &bloom.Intensity, 0.0f, 8.0f, "%.3f");
    bloomChanged |= ImGui::SliderInt("Blur iterations", &bloom.BlurIterations, 1, 16);
    bloomChanged |= ImGui::Checkbox("Extract by max RGB channel", &bloom.ExtractMaxChannel);
    ImGui::TextDisabled("Bright parts of the HDR scene. More iterations cost more GPU time.");
    if (bloomChanged)
    {
        postProcess.GetBloomPass().SetSettings(bloom);
        changed = true;
    }
    ImGui::SeparatorText("Tone mapping");
    changed |= ImGui_ToneMappingSettings::Draw(postProcess.GetToneMappingPass());
    ImGui::SeparatorText("Color grading");
    ColorGradingSettings grading = postProcess.GetColorGradingPass().GetSettings();
    bool gradingChanged = ImGui::Checkbox("Color grading enabled", &grading.Enabled);
    gradingChanged |= ImGui::SliderFloat("Contrast", &grading.Contrast, 0.0f, 2.0f, "%.3f");
    gradingChanged |= ImGui::SliderFloat("Saturation", &grading.Saturation, 0.0f, 2.0f, "%.3f");
    gradingChanged |= ImGui::SliderFloat("Temperature", &grading.Temperature, -1.0f, 1.0f, "%.3f");
    if (gradingChanged)
    {
        postProcess.GetColorGradingPass().SetSettings(grading);
        changed = true;
    }
    ImGui::SeparatorText("Anti-aliasing");
    FxaaSettings fxaa = postProcess.GetFxaaPass().GetSettings();
    if (ImGui::Checkbox("FXAA enabled", &fxaa.Enabled))
    {
        postProcess.GetFxaaPass().SetSettings(fxaa);
        changed = true;
    }
    return changed;
}
