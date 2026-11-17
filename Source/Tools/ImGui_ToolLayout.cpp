#include "Tools/ImGui_ToolLayout.h"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>

#include <imgui.h>
#include <imgui_internal.h>

namespace
{
    using Panel = ImGui_ToolLayout::Panel;
    constexpr std::array<const char*, static_cast<size_t>(Panel::Count)> kNames = {
        "Scene Contents (F3)", "Inspector (F3)", "Runtime Camera (F3)", "Runtime Lighting (F3)",
        "Performance (F3)", "Lucian Editor (F3)###Animation Transitions (F3)", "Rendering / Post Process (F3)", "Gizmos (F3)", "Placement Tools (F3)"
    };
    constexpr std::array<bool, kNames.size()> kDefaultOpen = {true, true, true, true, true, false, false, true, true};
    std::array<bool, kNames.size()> s_Open = kDefaultOpen;

    // 配置一覧を左、Inspector を右、診断ウィンドウを下に並べる。
    void BuildDefaultLayout(ImGuiID dockspaceId, const ImGuiViewport& viewport)
    {
        ImGui::DockBuilderRemoveNode(dockspaceId);
        ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockspaceId, viewport.WorkSize);
        ImGuiID center = dockspaceId;
        const ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.26f, nullptr, &center);
        const ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.28f, nullptr, &center);
        const ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.45f, nullptr, &center);
        ImGui::DockBuilderDockWindow(ImGui_ToolLayout::GetName(Panel::Stage), left);
        ImGui::DockBuilderDockWindow(ImGui_ToolLayout::GetName(Panel::Inspector), right);
        ImGui::DockBuilderDockWindow(ImGui_ToolLayout::GetName(Panel::Placement), right);
        ImGui::DockBuilderDockWindow(ImGui_ToolLayout::GetName(Panel::Animation), right);
        ImGui::DockBuilderDockWindow(ImGui_ToolLayout::GetName(Panel::Rendering), right);
        for (Panel panel : {Panel::Camera, Panel::Lighting, Panel::Performance, Panel::Gizmos})
        {
            ImGui::DockBuilderDockWindow(ImGui_ToolLayout::GetName(panel), bottom);
        }
        ImGui::DockBuilderFinish(dockspaceId);
    }

    void FitFloatingWindows(const ImGuiViewport& viewport)
    {
        // 縮小・保存済み配置の復元後も操作部分を画面内へ戻す。ドラッグ中は介入しない。
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) return;

        for (const char* name : kNames)
        {
            ImGuiWindow* window = ImGui::FindWindowByName(name);
            if (!window)
            {
                continue;
            }
            ImGuiDockNode* root = (window->DockNode) ? ImGui::DockNodeGetRootNode(window->DockNode) : nullptr;
            if (root && root->IsDockSpace())
            {
                continue;
            }
            const ImVec2 oldSize = (root) ? root->Size : window->SizeFull;
            const ImVec2 oldPosition = (root) ? root->Pos : window->Pos;
            const ImVec2 size(std::min(oldSize.x, viewport.WorkSize.x), std::min(oldSize.y, viewport.WorkSize.y));
            const ImVec2 position(
                std::clamp(oldPosition.x, viewport.WorkPos.x, viewport.WorkPos.x + viewport.WorkSize.x - size.x),
                std::clamp(oldPosition.y, viewport.WorkPos.y, viewport.WorkPos.y + viewport.WorkSize.y - size.y));
            if (size.x == oldSize.x && size.y == oldSize.y && position.x == oldPosition.x && position.y == oldPosition.y)
            {
                continue;
            }
            if (root)
            {
                ImGui::DockBuilderSetNodeSize(root->ID, size);
                ImGui::DockBuilderSetNodePos(root->ID, position);
            }
            else
            {
                ImGui::SetWindowSize(window, size);
                ImGui::SetWindowPos(window, position);
            }
            ImGui::MarkIniSettingsDirty();
        }
    }
}

const char* ImGui_ToolLayout::GetName(Panel panel) { return kNames[static_cast<size_t>(panel)]; }
bool& ImGui_ToolLayout::GetOpenState(Panel panel) { return s_Open[static_cast<size_t>(panel)]; }

void ImGui_ToolLayout::Draw(bool isVisible)
{
    const ImGuiID dockspaceId = ImHashStr("F3ToolDockSpace");
    if (!isVisible)
    {
        if (ImGui::DockBuilderGetNode(dockspaceId))
        {
            ImGui::DockSpace(dockspaceId, {}, ImGuiDockNodeFlags_KeepAliveOnly);
        }
        return;
    }
    bool isResetLayout = false;
    if (ImGui::BeginMainMenuBar())
    {
        if (ImGui::BeginMenu("Windows"))
        {
            ImGui::TextDisabled("Editors");
            for (Panel panel : {Panel::Stage, Panel::Inspector, Panel::Placement, Panel::Animation, Panel::Rendering})
            {
                if (ImGui::MenuItem(GetName(panel), nullptr, &GetOpenState(panel)))
                {
                    ImGui::MarkIniSettingsDirty();
                }
            }
            ImGui::Separator();
            ImGui::TextDisabled("Runtime inspection");
            for (Panel panel : {Panel::Camera, Panel::Lighting, Panel::Performance, Panel::Gizmos})
            {
                if (ImGui::MenuItem(GetName(panel), nullptr, &GetOpenState(panel)))
                {
                    ImGui::MarkIniSettingsDirty();
                }
            }
            ImGui::Separator();
            isResetLayout = ImGui::MenuItem("Reset layout");
            ImGui::EndMenu();
        }
        ImGui::TextDisabled("F3: hide tools | Drag tabs to dock");
        ImGui::EndMainMenuBar();
    }
    const ImGuiViewport& viewport = *ImGui::GetMainViewport();
    if (viewport.WorkSize.x <= 0.0f || viewport.WorkSize.y <= 0.0f)
    {
        if (ImGui::DockBuilderGetNode(dockspaceId))
        {
            ImGui::DockSpace(dockspaceId, {}, ImGuiDockNodeFlags_KeepAliveOnly);
        }
        return;
    }
    if (isResetLayout)
    {
        s_Open = kDefaultOpen;
    }
    // サイズ変更時は ImGui に分割比率の調整を任せ、利用者の配置を作り直さない。
    if (isResetLayout || !ImGui::DockBuilderGetNode(dockspaceId))
    {
        BuildDefaultLayout(dockspaceId, viewport);
    }
    FitFloatingWindows(viewport);
    ImGui::DockSpaceOverViewport(dockspaceId, &viewport,
        ImGuiDockNodeFlags_PassthruCentralNode | ImGuiDockNodeFlags_NoDockingOverCentralNode);
}

void ImGui_ToolLayout::Load(const nlohmann::json& settings)
{
    s_Open = kDefaultOpen;
    const std::string ini = (settings.value("toolLayoutVersion", 0) == 2) ? settings.value("toolLayout", std::string{}) : std::string{};
    std::array<bool, kNames.size()> open = kDefaultOpen;
    if (settings.contains("toolWindows"))
    {
        const nlohmann::json& windows = settings.at("toolWindows");
        if (!windows.is_object())
        {
            throw std::runtime_error("Tool window settings must be a JSON object.");
        }
        // 表示名を変えても以前の Animation ウィンドウの開閉状態を引き継ぐ。
        open[static_cast<size_t>(Panel::Animation)] = windows.value("Animation Transitions (F3)", false);
        for (size_t index = 0; index < kNames.size(); ++index)
        {
            open[index] = windows.value(kNames[index], open[index]);
        }
    }
    s_Open = open;
    if (!ini.empty())
    {
        ImGui::LoadIniSettingsFromMemory(ini.c_str(), ini.size());
    }
}

void ImGui_ToolLayout::Save(nlohmann::ordered_json& settings)
{
    settings["toolLayoutVersion"] = 2;
    settings["toolLayout"] = ImGui::SaveIniSettingsToMemory();
    settings["toolWindows"] = nlohmann::ordered_json::object();
    for (size_t index = 0; index < kNames.size(); ++index)
    {
        settings["toolWindows"][kNames[index]] = s_Open[index];
    }
}
