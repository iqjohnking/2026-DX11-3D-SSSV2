#pragma once

#include <imgui.h>

/// 直前の項目に付ける、共通のフォントと折り返し幅のツールチップ。
namespace ImGui_Tooltip
{
    inline ImFont* s_Font = nullptr;

    inline void Show(const char* description, const char* details = nullptr)
    {
        if (!ImGui::BeginItemTooltip()) return;

        ImGui::PushFont(s_Font);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 28.0f);
        ImGui::TextUnformatted(description);
        if (details)
        {
            ImGui::Spacing();
            ImGui::TextUnformatted(details);
        }
        ImGui::PopTextWrapPos();
        ImGui::PopFont();
        ImGui::EndTooltip();
    }
}
