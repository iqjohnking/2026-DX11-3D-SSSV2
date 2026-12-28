#pragma once

#include <imgui.h>

#include "Tools/ImGui_ConfirmDialog.h"

/// 設定画面の共通の保存・再読み込みボタンを描く。必要に応じて適用ボタンも出す。
namespace ImGui_SettingsBar
{
    inline void PushFieldWidth()
    {
        const float width = ImGui::GetContentRegionAvail().x;
        ImGui::PushItemWidth(width >= 330.0f ? -210.0f : 120.0f);
    }

    inline void Search(ImGuiTextFilter& filter, const char* hint, bool hasMatch, const char* emptyMessage)
    {
        ImGui::TextUnformatted("Search");
        if (filter.InputBuf[0] != '\0')
        {
            ImGui::SameLine();
            if (ImGui::SmallButton("Clear"))
            {
                filter.Clear();
            }
        }
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::InputTextWithHint("##Search", hint, filter.InputBuf, IM_ARRAYSIZE(filter.InputBuf)))
        {
            filter.Build();
        }
        else if (filter.IsActive() && !hasMatch)
        {
            ImGui::TextWrapped("%s", emptyMessage);
        }
    }

    inline void SameLineIfFits(const char* text)
    {
        const ImGuiStyle& style = ImGui::GetStyle();
        const float width = ImGui::CalcTextSize(text).x + 2.0f * style.FramePadding.x + style.ItemSpacing.x;
        if (ImGui::GetItemRectMax().x + width <= ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x)
        {
            ImGui::SameLine();
        }
    }

    enum class Action { None, Save, Reload, Apply };
    // 未保存の印と、設定の誤りや注意の文で共用する色。
    inline constexpr ImVec4 kWarningColor{1.0f, 0.75f, 0.25f, 1.0f};

    // Takes effect の決まった言い方。どの頁も同じ言葉で、いつ遊びに効くかを示す。
    inline constexpr const char* kLive = "Live. Save writes the file.";
    inline constexpr const char* kOnApply = "On Apply. Save applies and writes the file.";
    inline constexpr const char* kOnRestart = "When the stage restarts. Save writes the file.";

    /// 頁の先頭の一行。左に見出し、右に値。
    inline void Row(const char* label, const char* value)
    {
        ImGui::TextDisabled("%s", label);
        if (ImGui::GetContentRegionAvail().x > ImGui::GetFontSize() * 17.0f)
        {
            ImGui::SameLine(ImGui::GetFontSize() * 7.0f);
        }
        // 狭い窓では単語を一文字ずつ折り返さず、横スクロールで読める幅を残す。
        const float minWidth = ImGui::GetFontSize() * 10.0f;
        const float wrapPosition = ImGui::GetCursorPosX() + minWidth;
        ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x < minWidth ? wrapPosition : 0.0f);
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
        SameLineIfFits("Reload");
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
        if (ImGui_ConfirmDialog::Begin("Discard unsaved changes?"))
        {
            const char* prompt = hasManualApply
                ? "Reload and apply saved settings? Unsaved changes will be discarded."
                : "Reload saved settings and discard unsaved changes?";
            ImGui::TextUnformatted(prompt);
            if (ImGui_ConfirmDialog::DrawButtons("Reload") == ImGui_ConfirmDialog::Result::Confirmed)
            {
                action = Action::Reload;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        if (hasManualApply)
        {
            SameLineIfFits("Apply");
            if (ImGui::Button("Apply"))
            {
                action = Action::Apply;
            }
        }
        SameLineIfFits("* Unsaved");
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
