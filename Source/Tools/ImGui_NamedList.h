#pragma once

#include <algorithm>
#include <array>
#include <cstdio>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>

#include "Tools/Editor/NamedList.h"
#include "Tools/ImGui_ConfirmDialog.h"
#include "Tools/ImGui_SettingsBar.h"

/// 名前を付けて保存し、ほかの設定が名前で選ぶ項目の一覧。追加・複製・改名・削除の釦、並び、決まりをどの画面でも同じにする。
/// 使われている項目は消せず、使っている場所を見せる。コードが名前で使う項目は改名も削除もできない。
/// DrawButtons を一覧の上に置き、その下で DrawList を呼ぶ。一覧を自分で描く画面は、項目ごとに DrawRow を呼ぶ。
namespace ImGui_NamedList
{
    using NamedList::Action;
    using NamedList::Change;

    // ----- 名前の入力 -----

    /// 名前はファイルの鍵とイベントの文字列に使うので、英数字と _ に限る。
    inline bool IsValidName(const std::string& name)
    {
        return !name.empty() && std::all_of(name.begin(), name.end(),
            [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; });
    }

    /// base が使われていれば、後ろに番号を付けた空いている名前を返す。
    template <typename Items>
    std::string UniqueName(const Items& items, const std::string& base)
    {
        if (!items.contains(base)) return base;
        for (int number = 2;; ++number)
        {
            const std::string candidate = base + std::to_string(number);
            if (!items.contains(candidate)) return candidate;
        }
    }

    /// 名前を入力させる確認画面の状態。
    struct NameInput
    {
        std::string Title;
        std::string ConfirmLabel;
        std::array<char, 64> Buffer{};
        std::string Error;
        bool IsOpenRequested = false;
    };

    inline void OpenNameInput(NameInput& input, const char* title, const char* confirmLabel, const std::string& initialName)
    {
        input = {};
        input.Title = title;
        input.ConfirmLabel = confirmLabel;
        std::snprintf(input.Buffer.data(), input.Buffer.size(), "%s", initialName.c_str());
        input.IsOpenRequested = true;
    }

    /// 使える名前で確定したフレームだけ、その名前を返す。findError は名前を受け取り、使えない理由を返す（使えれば空）。
    template <typename FindError>
    std::optional<std::string> DrawNameInput(NameInput& input, const char* note, const FindError& findError)
    {
        const std::string title = input.Title + "###NameInput";
        if (std::exchange(input.IsOpenRequested, false))
        {
            ImGui::OpenPopup(title.c_str());
        }
        if (!ImGui_ConfirmDialog::Begin(title.c_str())) return std::nullopt;

        std::optional<std::string> confirmedName;
        if (note)
        {
            ImGui::TextDisabled("%s", note);
        }
        if (ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::InputText("Name", input.Buffer.data(), input.Buffer.size());
        if (!input.Error.empty())
        {
            ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "%s", input.Error.c_str());
        }
        if (ImGui_ConfirmDialog::DrawButtons(input.ConfirmLabel.c_str()) == ImGui_ConfirmDialog::Result::Confirmed)
        {
            const std::string name = input.Buffer.data();
            input.Error = IsValidName(name) ? findError(name) : "Use letters, digits and _ only.";
            if (input.Error.empty())
            {
                confirmedName = name;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
        return confirmedName;
    }

    // ----- 一覧 -----

    /// 画面ごとに違う決まり。
    struct Rules
    {
        /// 追加する項目の、最初に入れておく名前。
        const char* NewName = "New";
        /// 追加の確認に添える一文。なければ nullptr。
        const char* AddNote = nullptr;
        /// 改名の確認に添える一文。参照先をいつ書き換えるかを伝える。
        const char* RenameNote = "Settings that use this name are updated when you Save.";
        /// 削除の確認に添える一文。なければ nullptr。
        const char* DeleteNote = nullptr;
        /// この項目を使っている場所。空でなければ消せない。
        std::function<std::vector<std::string>(const std::string& name)> FindUsers;
        /// コードが名前で直接使う項目なら、そのファイル名。使わなければ nullptr。該当する項目がない画面では空でよい。
        std::function<const char*(const std::string& name)> FindCodeUser;
        /// 参照先を保存時に書き換える画面だけが渡す。
        const NamedList::PendingRenames* Renames = nullptr;
    };

    /// 画面が持ち続ける、一覧の表示の状態。
    struct State
    {
        /// 選んだ項目が見える位置まで、次の描画で一覧を送る。
        bool IsScrollRequested = false;
        // 確認画面で確定を待っている操作と、その対象。
        Action Requested = Action::None;
        std::string Source;
        NameInput Input;
        std::vector<std::string> Users;
    };

    /// 追加・複製・改名・削除の釦と確認画面。確定した操作だけを返し、データの変更は呼び出し側に任せる。
    template <typename Items>
    Change DrawButtons(State& state, const Rules& rules, const Items& items, const std::string& selectedName)
    {
        constexpr const char* kDeletePopup = "Delete?###NamedListDelete";
        const bool isSelected = items.contains(selectedName);
        const bool isCodeUsed = isSelected && rules.FindCodeUser && rules.FindCodeUser(selectedName);
        const auto requestName = [&](Action action, const char* label, const std::string& initialName)
        {
            state.Requested = action;
            state.Source = selectedName;
            OpenNameInput(state.Input, label, label, initialName);
        };
        ImGui::PushID(&state);
        if (ImGui::Button("Add"))
        {
            requestName(Action::Add, "Add", UniqueName(items, rules.NewName));
        }
        ImGui_SettingsBar::SameLineIfFits("Duplicate");
        ImGui::BeginDisabled(!isSelected);
        if (ImGui::Button("Duplicate"))
        {
            requestName(Action::Duplicate, "Duplicate", UniqueName(items, selectedName + "Copy"));
        }
        ImGui_SettingsBar::SameLineIfFits("Rename");
        ImGui::BeginDisabled(isCodeUsed);
        if (ImGui::Button("Rename"))
        {
            requestName(Action::Rename, "Rename", selectedName);
        }
        ImGui_SettingsBar::SameLineIfFits("Delete");
        if (ImGui::Button("Delete"))
        {
            state.Requested = Action::Delete;
            state.Source = selectedName;
            state.Users = rules.FindUsers(selectedName);
            ImGui::OpenPopup(kDeletePopup);
        }
        ImGui::EndDisabled();
        ImGui::EndDisabled();

        Change change;
        const char* note = nullptr;
        if (state.Requested == Action::Add)
        {
            note = rules.AddNote;
        }
        else if (state.Requested == Action::Rename)
        {
            note = rules.RenameNote;
        }
        const std::string renameSource = state.Requested == Action::Rename ? state.Source : std::string{};
        const std::optional<std::string> newName = DrawNameInput(state.Input, note,
            [&](const std::string& name) -> std::string
            {
                if (items.contains(name)) return "That name is already used.";
                if (rules.Renames && rules.Renames->IsReserved(name, renameSource)) return "That name was just renamed. Save before using it again.";
                return {};
            });
        if (newName)
        {
            change = {state.Requested, state.Source, *newName};
            state.IsScrollRequested = true;
        }

        if (ImGui_ConfirmDialog::Begin(kDeletePopup))
        {
            // 使われている項目を消すと、使っている設定を読み込めなくなるため消せない。
            const bool canDelete = state.Users.empty();
            if (canDelete)
            {
                ImGui::Text("Delete \"%s\"? Nothing uses it.", state.Source.c_str());
                if (rules.DeleteNote)
                {
                    ImGui::TextDisabled("%s", rules.DeleteNote);
                }
            }
            else
            {
                ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "\"%s\" cannot be deleted. It is still used by:", state.Source.c_str());
                for (const std::string& user : state.Users)
                {
                    ImGui::BulletText("%s", user.c_str());
                }
            }
            if (ImGui_ConfirmDialog::DrawButtons("Delete", canDelete) == ImGui_ConfirmDialog::Result::Confirmed)
            {
                change = {Action::Delete, state.Source, {}};
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
        return change;
    }

    /// 一覧の一行。選ばれていない項目が押されたら true。項目ごとに保存する画面は、未保存の項目に印を付ける。
    inline bool DrawRow(State& state, const Rules& rules, const std::string& name, const std::string& selectedName, bool isModified = false)
    {
        const bool isSelected = name == selectedName;
        const char* codeUser = rules.FindCodeUser ? rules.FindCodeUser(name) : nullptr;
        const std::string label = name + (isModified ? " *" : "") + (codeUser ? "  [code]" : "") + "###" + name;
        const bool isClicked = ImGui::Selectable(label.c_str(), isSelected);
        if (codeUser)
        {
            ImGui::SetItemTooltip("Used by name in %s. It cannot be renamed or deleted.", codeUser);
        }
        if (isSelected && std::exchange(state.IsScrollRequested, false))
        {
            ImGui::SetScrollHereY(0.5f);
        }
        return isClicked && !isSelected;
    }

    /// 一覧の枠。選んでいる項目を借用で返し、選択がなければ案内を出して nullptr を返す。
    template <typename Map>
    typename Map::mapped_type* DrawList(State& state, const Rules& rules, Map& items, std::string& selectedName)
    {
        ImGui::PushID(&state);
        if (ImGui::BeginListBox("##List", ImVec2(-FLT_MIN, 6.0f * ImGui::GetTextLineHeightWithSpacing())))
        {
            for (const auto& [name, item] : items)
            {
                if (DrawRow(state, rules, name, selectedName))
                {
                    selectedName = name;
                }
            }
            ImGui::EndListBox();
        }
        ImGui::PopID();
        const auto selected = items.find(selectedName);
        if (selected == items.end())
        {
            ImGui::TextDisabled("Select an item to edit, or choose Add.");
            return nullptr;
        }
        ImGui::Text("Editing: %s", selectedName.c_str());
        return &selected->second;
    }
}
