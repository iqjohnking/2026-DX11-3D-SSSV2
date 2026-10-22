#include "ImGui_ToneMappingSettings.h"

#include <imgui.h>
#include "ToneMappingPass.h"

bool ImGui_ToneMappingSettings::Draw(ToneMappingPass& toneMappingPass)
{
    ToneMappingSettings settings = toneMappingPass.GetSettings();
    bool changed = ImGui::Checkbox("Tone mapping", &settings.Enabled);
    changed |= ImGui::SliderFloat("Exposure", &settings.Exposure, 0.01f, 16.0f, "%.3f", ImGuiSliderFlags_Logarithmic);
    ImGui::TextDisabled("Khronos PBR Neutral. Off clamps HDR to 0-1.");
    if (changed) toneMappingPass.SetSettings(settings);
    return changed;
}
