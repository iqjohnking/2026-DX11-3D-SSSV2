#include "DebugUI_StagePlatform.h"

#include <cmath>
#include <imgui.h>

#include "DebugUI_StageTerrainBase.h"
#include "StagePlatform.h"

void DebugUI_StagePlatform::Draw(StagePlatform& platform)
{
    ImGui::SeparatorText("Platform");
    auto transform = platform.GetTransform();
    const DirectX::SimpleMath::Vector3 localSize(platform.GetWidth(), platform.GetHeight(), platform.GetDepth());
    auto size = localSize * transform.GetScale();
    if (ImGui::DragFloat3("Size (W/H/D)", &size.x, 0.05f, 0.01f, 1000.0f,
        "%.3f", ImGuiSliderFlags_AlwaysClamp) &&
        std::isfinite(size.x) && std::isfinite(size.y) && std::isfinite(size.z))
    {
        // 寸法は拡大率で表し、描画と Collider が同じ形を使う。
        transform.SetScale(size / localSize);
        platform.SetTransform(transform);
    }
    DebugUI_StageTerrainBase::Draw(platform);
}
