#include "DebugUI_Shader.h"

#include <string>

#include <imgui.h>

#include "ObjectManager.h"
#include "LucianCharacter.h"
#include "ObjectBase.h"
#include "RenderingSettings.h"
#include "SceneBase.h"

namespace
{
    enum class ParameterSet
    {
        BodyToon,
        FaceSDF,
        AreaMask,
        AlphaDither,
    };

    void DrawToonArea(ToonAreaSettings& settings, bool drawMinLight, float maxSmoothness)
    {
        ImGui::ColorEdit3(
            "Shadow color (linear)",
            &settings.ShadowColor.x,
            ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
        ImGui::SliderFloat("Shadow threshold", &settings.ShadowThreshold, 0.0f, 1.0f);
        ImGui::SliderFloat("Shadow smoothness", &settings.ShadowSmoothness, 0.0f, maxSmoothness);
        if (drawMinLight)
            ImGui::SliderFloat("Minimum light", &settings.MinLight, 0.0f, 1.0f);
    }

    void DrawAlphaDither(LucianCharacter* character)
    {
        if (!character)
        {
            ImGui::TextDisabled("Select LucianCharacter in Objects (F3) to edit these values.");
            return;
        }

        AlphaDitherParams& params = character->GetAlphaDitherParams();
        ImGui::DragFloat(
            "Near fade end",
            &params.NearFadeEnd,
            0.05f,
            0.0f,
            params.NearFadeStart,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        ImGui::DragFloat(
            "Near fade start",
            &params.NearFadeStart,
            0.05f,
            params.NearFadeEnd,
            100.0f,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        ImGui::DragFloat(
            "Far fade start",
            &params.FarFadeStart,
            0.25f,
            0.0f,
            params.FarFadeEnd,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        ImGui::DragFloat(
            "Far fade end",
            &params.FarFadeEnd,
            0.25f,
            params.FarFadeStart,
            1000.0f,
            "%.2f",
            ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderFloat("Dither pattern size", &params.DitherPatternSize, 1.0f, 32.0f, "%.1f");
    }

    void DrawSceneSettingsActions(SceneBase& scene, LucianCharacter* lucian)
    {
        static std::string message;
        if (ImGui::Button("Save Scene Settings"))
            RenderingSettings::SaveSceneSettings(scene, message, lucian);
        ImGui::SameLine();
        if (ImGui::Button("Reload Saved"))
            RenderingSettings::LoadSceneSettings(scene, message, lucian);
        ImGui::SameLine();
        if (ImGui::Button("Restore Defaults"))
        {
            RenderingSettings::ResetSceneSettings(scene, lucian);
            message = "Restored scene rendering defaults. Save to keep them.";
        }
        if (lucian)
            ImGui::TextDisabled("Includes the Lucian selected in Objects (F3).");
        else
            ImGui::TextDisabled("Scene only. Select Lucian in Objects (F3) to include its shader settings.");
        if (!message.empty())
            ImGui::TextWrapped("%s", message.c_str());
        ImGui::TextDisabled("config/rendering.json (next to executable)");
    }
}

void DebugUI_Shader::Draw(SceneBase* scene, std::uint64_t selectedObjectId)
{
    ImGui::SetNextWindowPos(ImVec2(510.0f, 560.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(430.0f, 500.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Shader (F3)", nullptr, ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::End();
        return;
    }

    static auto selectedParameterSet = static_cast<int>(ParameterSet::FaceSDF);
    const char* parameterSets[] = {"Body Toon", "Face SDF", "Area Mask", "Alpha Dither"};
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::Combo("Shader parameters", &selectedParameterSet, parameterSets, IM_ARRAYSIZE(parameterSets));
    ImGui::Separator();

    if (!scene)
    {
        ImGui::TextDisabled("No active scene.");
        ImGui::End();
        return;
    }

    ObjectBase* selectedObject = ObjectManager::GetInstance()->FindObject(selectedObjectId);
    if (selectedObject && selectedObject->IsDestroyRequested())
        selectedObject = nullptr;
    auto* lucian = dynamic_cast<LucianCharacter*>(selectedObject);

    DrawSceneSettingsActions(*scene, lucian);
    ImGui::Separator();

    switch (static_cast<ParameterSet>(selectedParameterSet))
    {
    case ParameterSet::BodyToon:
        DrawToonArea(scene->GetToonSettings().BodyToon, true, 0.5f);
        break;
    case ParameterSet::FaceSDF:
    {
        if (lucian)
        {
            bool enabled = lucian->IsFaceSDFEnabled();
            if (ImGui::Checkbox("Use Face SDF", &enabled))
                lucian->SetFaceSDFEnabled(enabled);
        }
        else
        {
            ImGui::TextDisabled("Select LucianCharacter in Objects (F3) to toggle Face SDF.");
        }
        ImGui::TextDisabled("Face SDF uses the scene's Face Toon color and shadow controls.");
        DrawToonArea(scene->GetToonSettings().FaceToon, false, 0.001f);
        break;
    }
    case ParameterSet::AreaMask:
    {
        ToonSettings& settings = scene->GetToonSettings();
        ImGui::SliderFloat("Face / body threshold", &settings.MaskThreshold, 0.0f, 1.0f);
        ImGui::SliderFloat("Boundary smoothness", &settings.MaskSmoothness, 0.0f, 0.5f);
        bool showAreaMask = settings.ShowAreaMask > 0.5f;
        if (ImGui::Checkbox("Show area mask", &showAreaMask))
            settings.ShowAreaMask = showAreaMask ? 1.0f : 0.0f;
        ImGui::TextDisabled("These values apply to objects with an area mask.");
        break;
    }
    case ParameterSet::AlphaDither:
        DrawAlphaDither(lucian);
        break;
    }

    ImGui::End();
}
