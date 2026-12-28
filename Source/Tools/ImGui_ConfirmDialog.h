#pragma once

#include <string>
#include <imgui.h>

/// 開発用 UI の確認画面。位置・釦の並び・キーをどの画面でも同じにする。
/// 開くのは ImGui::OpenPopup。Begin が true の間に本文と DrawButtons を描き、ImGui::EndPopup で閉じる。
namespace ImGui_ConfirmDialog
{
    enum class Result { None, Confirmed, Cancelled };

    inline bool Begin(const char* title)
    {
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        return ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize);
    }

    /// 左に実行、右に取消。Enter で実行、Esc で取消。confirmLabel は OK ではなく、何をするかの動詞にする。
    /// 取消ではここで閉じる。実行は失敗して開いたままにする画面があるため、呼び出し側が CloseCurrentPopup で閉じる。
    inline Result DrawButtons(const char* confirmLabel, bool isConfirmEnabled = true, const char* confirmKeys = "Enter")
    {
        // 開いた一押しを、そのまま実行や取消として扱わない。
        const bool isKeyAccepted = !ImGui::IsWindowAppearing();
        const bool isEnterPressed = isKeyAccepted &&
            (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
        const bool isEscapePressed = isKeyAccepted && ImGui::IsKeyPressed(ImGuiKey_Escape, false);
        const std::string label = std::string(confirmLabel) + " (" + confirmKeys + ")###Confirm";
        ImGui::BeginDisabled(!isConfirmEnabled);
        const bool isConfirmClicked = ImGui::Button(label.c_str());
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel (Esc)") || isEscapePressed)
        {
            ImGui::CloseCurrentPopup();
            return Result::Cancelled;
        }
        return isConfirmClicked || (isConfirmEnabled && isEnterPressed) ? Result::Confirmed : Result::None;
    }
}
