#include "Tools/Debug/ImGui_SceneSwitcher.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include <imgui.h>

#include "Input/InputManager.h"
#include "Scene/Definition/SceneDefinitionLoader.h"
#include "Scene/SceneBase.h"
#include "Scene/SceneManager.h"
#include "Scene/Scenes/GameScene.h"
#include "Tools/ImGui_ConfirmDialog.h"
#include "Tools/ImGui_SettingsBar.h"

namespace
{
    // 読み込めなかった関卡の理由。次に切り替えるまでメニューに出す。
    std::string s_Message;
    constexpr const char* kNextSceneConfirm = "Go to next scene?";
    bool s_IsNextSceneConfirmOpen = false;

    // 遊べる関卡。title_ で始まるファイルは標題の背景なので出さない。
    std::vector<std::string> ListStageFiles()
    {
        std::vector<std::string> paths;
        std::string error;
        for (const auto& path : SceneDefinitionLoader::ListStages(error))
        {
            const std::string name = path.substr(path.find_last_of('/') + 1);
            if (name.starts_with("title_")) continue;
            paths.push_back(path);
        }
        if (!error.empty())
        {
            s_Message = error;
        }
        return paths;
    }

    // ファイル名を読める名前にする。sandglass_route_20261201.json → Sandglass route 2026-12-01。
    std::string StageLabel(const std::string& path)
    {
        std::string name = std::filesystem::path(path).stem().string();
        std::replace(name.begin(), name.end(), '_', ' ');
        if (!name.empty()) name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
        const std::size_t length = name.size();
        if (length >= 8 && std::all_of(name.end() - 8, name.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
        {
            name.insert(length - 2, "-");
            name.insert(length - 4, "-");
        }
        return name;
    }

    void StartGame(SceneManager& scenes, const std::string& stagePath)
    {
        SceneDefinition definition;
        if (!SceneDefinitionLoader::Load(stagePath, definition, s_Message)) return;
        scenes.ChangeScene(std::make_unique<GameScene>(std::move(definition), stagePath));
    }
}

void ImGui_SceneSwitcher::DrawMenu()
{
    const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance();
    if (!scenes) return;

    // 今の場面を名前に出す。関卡なら関卡ファイル名も出す。
    const SceneBase* current = scenes->GetCurrentScene();
    std::string label = "Scenes: ";
    if (!current) label += "(none)";
    else if (current->GetName() == SceneName::GAME && !current->GetSourcePath().empty()) label += StageLabel(current->GetSourcePath());
    else label += GetSceneNameText(current->GetName());
    if (!s_Message.empty()) label += " !";
    label += "###Scenes";
    if (!ImGui::BeginMenu(label.c_str())) return;

    // よく使う関卡を上に、標題と結算を下に置く。
    ImGui::BeginDisabled(scenes->IsLoading());
    ImGui::SeparatorText("Stages");
    for (const std::string& path : ListStageFiles())
    {
        const auto folder = path.substr(0, path.find_last_of('/'));
        const auto name = folder.substr(folder.find_last_of('/') + 1);
        std::string stage = StageLabel(path);
        if (!path.ends_with("/" + name + ".json"))
        {
            stage += " (" + name + ")";
        }
        if (ImGui::MenuItem((stage + "###" + path).c_str()))
        {
            s_Message.clear();
            StartGame(*scenes, path);
        }
        ImGui::SetItemTooltip("%s", path.c_str());
    }
    ImGui::SeparatorText("Screens");
    for (SceneName name : {SceneName::Title, SceneName::RESULT, SceneName::ShowcaseTitle, SceneName::StartMenuTitle})
    {
        if (ImGui::MenuItem(GetSceneNameText(name)))
        {
            s_Message.clear();
            scenes->ChangeScene(name);
        }
    }
    ImGui::EndDisabled();
    if (!s_Message.empty())
    {
        ImGui::Separator();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
        ImGui::TextColored(ImGui_SettingsBar::kWarningColor, "%s", s_Message.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::EndMenu();
}

void ImGui_SceneSwitcher::RequestNextSceneConfirm()
{
    s_IsNextSceneConfirmOpen = true;
}

bool ImGui_SceneSwitcher::IsNextSceneConfirmOpen()
{
    return s_IsNextSceneConfirmOpen;
}

void ImGui_SceneSwitcher::DrawNextSceneConfirm()
{
    if (!s_IsNextSceneConfirmOpen) return;

    if (!ImGui::IsPopupOpen(kNextSceneConfirm))
    {
        ImGui::OpenPopup(kNextSceneConfirm);
    }
    if (!ImGui_ConfirmDialog::Begin(kNextSceneConfirm)) return;

    // F7 は開いたときと同じ入力元で見る。ImGui 側の F7 は一フレーム遅れて届くことがあり、開いた一押しで確定してしまう。
    const std::shared_ptr<InputManager> input = InputManager::GetInstance();
    const bool isF7Pressed = !ImGui::IsWindowAppearing() && input && input->IsKeyPressed(VK_F7);
    ImGui::TextUnformatted("Leave the editor and go to the next scene?");
    const ImGui_ConfirmDialog::Result result = ImGui_ConfirmDialog::DrawButtons("Go", true, "F7 / Enter");
    const bool isCancelled = result == ImGui_ConfirmDialog::Result::Cancelled;
    const bool isConfirmed = !isCancelled && (isF7Pressed || result == ImGui_ConfirmDialog::Result::Confirmed);
    if (isConfirmed || isCancelled)
    {
        s_IsNextSceneConfirmOpen = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();

    const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance();
    if (isConfirmed && scenes)
    {
        scenes->ChangeToNextScene();
    }
}
