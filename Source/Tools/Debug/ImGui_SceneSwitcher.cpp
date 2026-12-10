#include "Tools/Debug/ImGui_SceneSwitcher.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>
#include <imgui.h>

#include "Scene/Definition/SceneDefinitionLoader.h"
#include "Scene/SceneBase.h"
#include "Scene/SceneManager.h"
#include "Scene/Scenes/GameScene.h"
#include "Tools/ImGui_ToolLayout.h"

namespace
{
    // 空なら GameScene の既定の関卡を使う。
    std::string s_StagePath;
    std::string s_Message;

    std::vector<std::string> ListStageFiles()
    {
        std::vector<std::string> paths;
        std::error_code error;
        for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator("assets/stage", error))
        {
            if (entry.is_regular_file() && entry.path().extension() == ".json")
            {
                paths.push_back("assets/stage/" + entry.path().filename().string());
            }
        }
        return paths;
    }

    void StartGame(SceneManager& scenes)
    {
        if (s_StagePath.empty())
        {
            scenes.ChangeScene(SceneName::GAME);
            return;
        }
        SceneDefinition definition;
        if (!SceneDefinitionLoader::Load(s_StagePath, definition, s_Message)) return;
        scenes.ChangeScene(std::make_unique<GameScene>(std::move(definition), s_StagePath));
    }
}

void ImGui_SceneSwitcher::Draw()
{
    bool& isOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::Scenes);
    if (!isOpen) return;

    const std::shared_ptr<SceneManager> scenes = SceneManager::GetInstance();
    if (ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::Scenes), &isOpen) && scenes)
    {
        const SceneBase* current = scenes->GetCurrentScene();
        ImGui::Text("Current: %s", current ? GetSceneNameText(current->GetName()) : "(none)");
        ImGui::BeginDisabled(scenes->IsLoading());
        for (SceneName name : {SceneName::Title, SceneName::RESULT, SceneName::SilhouetteTitle, SceneName::LegacyTitle})
        {
            if (ImGui::Button(GetSceneNameText(name)))
            {
                s_Message.clear();
                scenes->ChangeScene(name);
            }
            ImGui::SameLine();
        }
        ImGui::NewLine();

        if (ImGui::Button("GAME"))
        {
            s_Message.clear();
            StartGame(*scenes);
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::BeginCombo("##Stage", s_StagePath.empty() ? "(default stage)" : s_StagePath.c_str()))
        {
            if (ImGui::Selectable("(default stage)", s_StagePath.empty()))
            {
                s_StagePath.clear();
            }
            for (const std::string& path : ListStageFiles())
            {
                if (ImGui::Selectable(path.c_str(), path == s_StagePath))
                {
                    s_StagePath = path;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        if (!s_Message.empty())
        {
            ImGui::TextWrapped("%s", s_Message.c_str());
        }
    }
    ImGui::End();
}
