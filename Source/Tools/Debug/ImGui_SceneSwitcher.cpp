#include "Tools/Debug/ImGui_SceneSwitcher.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include <imgui.h>

#include "Scene/Definition/SceneDefinitionLoader.h"
#include "Scene/SceneBase.h"
#include "Scene/SceneManager.h"
#include "Scene/Scenes/GameScene.h"
#include "Tools/ImGui_SettingsBar.h"

namespace
{
    // 読み込めなかった関卡の理由。次に切り替えるまでメニューに出す。
    std::string s_Message;

    // 遊べる関卡。title_ で始まるファイルは標題の背景なので出さない。
    std::vector<std::string> ListStageFiles()
    {
        std::vector<std::string> paths;
        std::error_code error;
        for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator("assets/stage", error))
        {
            const std::string name = entry.path().filename().string();
            if (entry.is_regular_file() && entry.path().extension() == ".json" && !name.starts_with("title_"))
            {
                paths.push_back("assets/stage/" + name);
            }
        }
        std::sort(paths.begin(), paths.end());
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
        if (ImGui::MenuItem(StageLabel(path).c_str()))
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
