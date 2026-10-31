#include "Tools/Editor/Rendering/ImGui_ToneMappingSettings.h"

#include <imgui.h>

#include "Graphics/Passes/PostProcess/ToneMappingPass.h"

bool ImGui_ToneMappingSettings::Draw(ToneMappingPass& toneMappingPass)
{
    ToneMappingSettings settings = toneMappingPass.GetSettings();
    bool isChanged = ImGui::Checkbox("Tone mapping", &settings.IsEnabled);
    isChanged |= ImGui::SliderFloat("Exposure", &settings.Exposure, 0.01f, 16.0f, "%.3f", ImGuiSliderFlags_Logarithmic);
    ImGui::TextDisabled("Khronos PBR Neutral. Off clamps HDR to 0-1.");
    if (isChanged)
    {
        toneMappingPass.SetSettings(settings);
    }
    return isChanged;
}
