#pragma once

#include <imgui.h>

/// 設定画面の共通の保存・再読み込みボタンを描く。必要に応じて適用ボタンも出す。
namespace ImGui_SettingsBar
{
    enum class Action { None, Save, Reload, Apply };
    // 未保存の印と、設定の誤りや注意の文で共用する色。
    inline constexpr ImVec4 kWarningColor{1.0f, 0.75f, 0.25f, 1.0f};

    // Takes effect の決まった言い方。どの頁も同じ言葉で、いつ遊びに効くかを示す。
    inline constexpr const char* kLive = "Live. Save writes the file.";
    inline constexpr const char* kOnApply = "On Apply. Save applies and writes the file.";
    inline constexpr const char* kOnRestart = "When the stage restarts. Save writes the file.";
    inline constexpr const char* kSavedImmediately = "Immediately, and saved at once.";

    /// 頁の先頭の一行。左に見出し、右に値。
    inline void Row(const char* label, const char* value)
    {
        ImGui::TextDisabled("%s", label);
        ImGui::SameLine(ImGui::GetFontSize() * 7.0f);
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(value);
        ImGui::PopTextWrapPos();
    }

    /// 保存先・影響する対象・効く時を三行で示す。保存の釦を持たない頁もこれを使う。
    inline void DrawInfo(const char* path, const char* affects, const char* effect)
    {
        Row("Saved to", path);
        Row("Affects", affects);
        Row("Takes effect", effect);
    }

    /// affects は値が効く対象（All stages、Player など）、path は保存先、effect は kLive などの効く時。id は同じ頁に複数置くときの区別。
    /// effect が kOnApply のときは Apply の釦も出す。
    inline Action Draw(const char* id, const char* affects, const char* path, const char* effect, bool isModified)
    {
        const bool hasManualApply = effect == kOnApply;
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
        DrawInfo(path, affects, effect);
        return action;
    }
}
