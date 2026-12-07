#pragma once

#include <imgui.h>

/// 設定画面の共通の保存・再読み込みボタンを描く。必要に応じて適用ボタンも出す。
namespace ImGui_SettingsBar
{
    enum class Action { None, Save, Reload, Apply };
    // 未保存の印と、設定の誤りや注意の文で共用する色。
    inline constexpr ImVec4 kWarningColor{1.0f, 0.75f, 0.25f, 1.0f};

    /// scope は値が効く範囲（all stages、all Lucian など）、path は保存先。id は同じ頁に複数置くときの区別。
    inline Action Draw(const char* id, const char* scope, const char* path, bool isModified, bool hasManualApply = false)
    {
        Action action = Action::None;
        ImGui::PushID(id);
        if (ImGui::Button("Save"))
        {
            action = Action::Save;
        }
        ImGui::SameLine();
        if (ImGui::Button("Reload"))
        {
            if (isModified || hasManualApply)
            {
                ImGui::OpenPopup("Discard unsaved changes?");
            }
            else
            {
                action = Action::Reload;
            }
        }
        if (ImGui::BeginPopupModal("Discard unsaved changes?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            const char* prompt = hasManualApply
                ? "Reload and apply saved settings? Unsaved changes will be discarded."
                : "Reload saved settings and discard unsaved changes?";
            ImGui::TextUnformatted(prompt);
            if (ImGui::Button("Reload"))
            {
                action = Action::Reload;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        if (hasManualApply)
        {
            ImGui::SameLine();
            if (ImGui::Button("Apply"))
            {
                action = Action::Apply;
            }
        }
        ImGui::SameLine();
        if (isModified)
        {
            ImGui::TextColored(kWarningColor, "* Unsaved");
        }
        else
        {
            ImGui::TextDisabled("Saved");
        }
        ImGui::PopID();
        ImGui::TextDisabled("Scope: %s | %s", scope, path);
        return action;
    }
}
