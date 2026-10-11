#include "DebugUI_ModelAppearance.h"

#include <imgui.h>

#include "ModelAppearance.h"

void DebugUI_ModelAppearance::Draw(ModelAppearance& appearance)
{
    ImGui::SeparatorText("Appearance");
    // 共有モデルの既定材質ではなく、この物件の色だけを編集する。
    ImGui::ColorEdit4("Tint (linear)", &appearance.Parameters.Tint.x,
        ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::ColorEdit3("Flash (linear)", &appearance.Parameters.Flash.x,
        ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
    ImGui::SliderFloat("Flash intensity", &appearance.Parameters.Flash.w, 0.0f, 1.0f);
}
