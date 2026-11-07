#include "Tools/Editor/Rendering/ImGui_ModelAppearance.h"

#include <algorithm>
#include <imgui.h>

#include "Camera/CameraInteractionSettings.h"
#include "Graphics/Material/AlphaDitherParams.h"
#include "Graphics/Material/OutlineSettings.h"

#include "Scene/Definition/SceneDefinition.h"

bool ImGui_ModelAppearance::Draw(SceneObjectAppearanceSettings& appearance)
{
    ImGui::SeparatorText("Appearance");
    // 共有モデルの既定材質ではなく、このオブジェクトの色だけを編集する。
    return ImGui::ColorEdit4(
        "Tint (linear)",
        &appearance.Tint.x,
        ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
}

bool ImGui_ModelAppearance::DrawOutline(OutlineSettings& outline)
{
    bool isChanged = ImGui::Checkbox("Outline enabled", &outline.IsEnabled);
    if (outline.IsEnabled)
    {
        isChanged |= ImGui::ColorEdit4("Outline color (linear)", &outline.Color.x);
        isChanged |= ImGui::DragFloat(
            "Near distance",
            &outline.NearDistance,
            0.1f,
            0.0f,
            outline.FarDistance,
            "%.2f world units",
            ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat(
            "Far distance",
            &outline.FarDistance,
            0.1f,
            outline.NearDistance,
            1000.0f,
            "%.2f world units",
            ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat(
            "Near expansion",
            &outline.NearExpansion,
            0.0005f,
            0.0f,
            1.0f,
            "%.4f world units",
            ImGuiSliderFlags_AlwaysClamp);
        isChanged |= ImGui::DragFloat(
            "Far expansion",
            &outline.FarExpansion,
            0.0005f,
            0.0f,
            1.0f,
            "%.4f world units",
            ImGuiSliderFlags_AlwaysClamp);
    }
    return isChanged;
}

// 上書きを有効にした時の初期値も、共通値を同じ範囲へ収めてから使う。
bool ImGui_ModelAppearance::DrawCameraDistanceFade(const char* label, CameraInteractionSettings& settings,
    const AlphaDitherParams& defaults)
{
    using AlphaDitherLimits::kMaxFarDistance;
    using AlphaDitherLimits::kMaxNearDistance;
    ImGui::SeparatorText(label);
    ImGui::PushID(label);
    bool isChanged = ImGui::Checkbox("Near fade enabled", &settings.IsNearFadeEnabled);
    isChanged |= ImGui::Checkbox("Far fade enabled", &settings.IsFarFadeEnabled);
    if (settings.IsFarFadeEnabled && !settings.FarFadeStart)
    {
        ImGui::Text("Inherited far fade: %.2f - %.2f", defaults.FarFadeStart, defaults.FarFadeEnd);
    }
    bool isNearOverride = settings.NearFadeEnd.has_value();
    if (ImGui::Checkbox("Override near distances", &isNearOverride))
    {
        if (isNearOverride)
        {
            const float end = std::clamp(defaults.NearFadeEnd, 0.0f, kMaxNearDistance);
            settings.NearFadeEnd = end;
            settings.NearFadeStart = std::clamp(defaults.NearFadeStart, end, kMaxNearDistance);
        }
        else
        {
            settings.NearFadeEnd.reset();
            settings.NearFadeStart.reset();
        }
        isChanged = true;
    }
    if (settings.NearFadeEnd && settings.NearFadeStart)
    {
        isChanged |= ImGui::DragFloat("Near fade end", &*settings.NearFadeEnd, 0.05f,
            0.0f, *settings.NearFadeStart, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        *settings.NearFadeEnd = std::clamp(*settings.NearFadeEnd, 0.0f, *settings.NearFadeStart);
        isChanged |= ImGui::DragFloat("Near fade start", &*settings.NearFadeStart, 0.05f,
            *settings.NearFadeEnd, kMaxNearDistance, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        *settings.NearFadeStart = std::clamp(*settings.NearFadeStart, *settings.NearFadeEnd, kMaxNearDistance);
    }
    bool isFarOverride = settings.FarFadeStart.has_value();
    if (ImGui::Checkbox("Override far distances", &isFarOverride))
    {
        if (isFarOverride)
        {
            const float start = std::clamp(defaults.FarFadeStart, 0.0f, kMaxFarDistance);
            settings.FarFadeStart = start;
            settings.FarFadeEnd = std::clamp(defaults.FarFadeEnd, start, kMaxFarDistance);
        }
        else
        {
            settings.FarFadeStart.reset();
            settings.FarFadeEnd.reset();
        }
        isChanged = true;
    }
    if (settings.FarFadeStart && settings.FarFadeEnd)
    {
        isChanged |= ImGui::DragFloat("Far fade start", &*settings.FarFadeStart, 0.25f,
            0.0f, *settings.FarFadeEnd, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        *settings.FarFadeStart = std::clamp(*settings.FarFadeStart, 0.0f, *settings.FarFadeEnd);
        isChanged |= ImGui::DragFloat("Far fade end", &*settings.FarFadeEnd, 0.25f,
            *settings.FarFadeStart, kMaxFarDistance, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        *settings.FarFadeEnd = std::clamp(*settings.FarFadeEnd, *settings.FarFadeStart, kMaxFarDistance);
    }
    ImGui::PopID();
    return isChanged;
}
