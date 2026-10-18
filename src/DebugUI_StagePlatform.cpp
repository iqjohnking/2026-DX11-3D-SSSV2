#include "DebugUI_StagePlatform.h"

#include <imgui.h>

#include "DebugUI_StageTerrainBase.h"
#include "StagePlatform.h"

void DebugUI_StagePlatform::Draw(StagePlatform& platform)
{
    ImGui::SeparatorText("Platform");
    ImGui::TextUnformatted("Original Size");
    DirectX::SimpleMath::Vector3 size(platform.GetWidth(), platform.GetHeight(), platform.GetDepth());
    if (ImGui::DragFloat3(
        "Size (X/Y/Z)",
        &size.x,
        0.05f,
        0.01f,
        1000.0f,
        "%.3f",
        ImGuiSliderFlags_AlwaysClamp))
    {
        std::string error;
        if (!platform.SetSize(size, error))
            ImGui::TextWrapped("%s", error.c_str());
    }
    DebugUI_StageTerrainBase::Draw(platform);
}
