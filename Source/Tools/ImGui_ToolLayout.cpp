#include "Tools/ImGui_ToolLayout.h"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>
#include <utility>

#include <imgui.h>
#include <imgui_internal.h>

namespace
{
    using Panel = ImGui_ToolLayout::Panel;
    constexpr std::array<const char*, static_cast<size_t>(Panel::Count)> kNames = {
        "Scene Contents (F3)", "Inspector (F3)", "Runtime Camera (F3)", "Runtime Lighting (F3)",
        "Performance (F3)", "Action Editor (F3)###Animation Transitions (F3)", "Depth Buffer (F3)", "UI (F3)",
        "Game Settings (F3)###Game Settings (F3)", "Particle Effects (F3)", "Movement Debug (temporary)", "Cutscene Editor (F3)", "Runtime Environment (F3)",
        "Player Preferences (ESC)", "Editor Preferences (F1)", "Enemy Combat (F3)"
    };
    constexpr std::array<bool, kNames.size()> kDefaultOpen = {true, true, true, true, true, false, false, false, false, false, true, false, true, false, false, false};
    std::array<bool, kNames.size()> s_Open = kDefaultOpen;
    // F3 が閉じている間に選んだ配置の初期化。次に F3 を開いたときに行う。
    bool s_IsLayoutResetPending = false;
    constexpr ImVec4 kModeOnColor{0.45f, 0.9f, 0.55f, 1.0f};

    // F3 が閉じている間に窓を選んだら、その窓を開いて F3 も開く。
    void PanelMenuItem(Panel panel, bool isToolsVisible, ImGui_ToolLayout::BarRequests& requests)
    {
        bool& isOpen = ImGui_ToolLayout::GetOpenState(panel);
        if (!ImGui::MenuItem(ImGui_ToolLayout::GetName(panel), nullptr, isOpen)) return;

        isOpen = !isToolsVisible || !isOpen;
        requests.IsToolsToggled |= !isToolsVisible;
        ImGui::MarkIniSettingsDirty();
    }

    void DrawWindowsMenu(bool isToolsVisible, ImGui_ToolLayout::BarRequests& requests)
    {
        if (!ImGui::BeginMenu("Windows")) return;

        ImGui::TextDisabled("Stage");
        for (Panel panel : {Panel::Stage, Panel::Inspector})
        {
            PanelMenuItem(panel, isToolsVisible, requests);
        }
        ImGui::TextDisabled("Game");
        for (Panel panel : {Panel::GameSettings, Panel::Animation, Panel::ParticleEffects, Panel::Cutscenes, Panel::UI})
        {
            PanelMenuItem(panel, isToolsVisible, requests);
        }
        ImGui::Separator();
        ImGui::TextDisabled("Player preferences");
        PanelMenuItem(Panel::PlayerPreferences, isToolsVisible, requests);
        ImGui::TextDisabled("Editor preferences");
        PanelMenuItem(Panel::EditorPreferences, isToolsVisible, requests);
        if (ImGui::MenuItem("Reset layout"))
        {
            s_IsLayoutResetPending = true;
            requests.IsToolsToggled |= !isToolsVisible;
        }
        ImGui::Separator();
        ImGui::TextDisabled("Debug");
        for (Panel panel : {Panel::Camera, Panel::Lighting, Panel::Environment, Panel::EnemyCombat,
            Panel::Performance, Panel::Depth, Panel::MovementDebug})
        {
            PanelMenuItem(panel, isToolsVisible, requests);
        }
        ImGui::EndMenu();
    }

    // ON は明るい色、OFF は灰色で示す切替項目。label の ### 以降は表示しない ID。
    bool ModeToggle(const std::string& label, bool isEnabled, bool isAvailable)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, isEnabled ? kModeOnColor : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        const bool isPressed = ImGui::MenuItem(label.c_str(), nullptr, false, isAvailable);
        ImGui::PopStyleColor();
        return isPressed;
    }

    // 左に F1 の状態、右端に F3 の状態。操作説明は F1 にマウスを載せたときだけ出す。
    void DrawModeToggles(bool isToolsVisible, const ImGui_ToolLayout::EditorStatus& editor, ImGui_ToolLayout::BarRequests& requests)
    {
        const std::string editorLabel = std::string("EDITOR (F1) ") + (editor.IsEnabled ? "ON" : "OFF") + "###EditorMode";
        requests.IsEditorToggled = ModeToggle(editorLabel, editor.IsEnabled, editor.IsAvailable);
        if (editor.IsEnabled)
        {
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("%s\nRMB drag / IJKL / right stick: look", editor.ClickHint);
            }
            if (editor.IsWaitingForEditorCamera)
            {
                ImGui::TextUnformatted("PAUSED | F1 to play cutscene");
            }
            else
            {
                ImGui::Text("%s | %s", editor.IsSimulating ? "SIMULATING" : "PAUSED", editor.Operation);
            }
            // ポーズ中は編集中の操作を残し、再開後に続けられるようにする。
            ImGui::BeginDisabled(!editor.IsAvailable);
            if (editor.CanCancelOperation)
            {
                requests.IsOperationCancelled = ImGui::MenuItem((std::string(editor.CancelLabel) + "###CancelOperation").c_str());
            }
            else
            {
                const char* targetLabel = editor.IsAreaSelectionEnabled ? "Pick: Area###SelectionTarget" : "Pick: Object###SelectionTarget";
                if (ImGui::BeginMenu(targetLabel))
                {
                    const bool isObjectSelected = ImGui::MenuItem("Object", nullptr, !editor.IsAreaSelectionEnabled);
                    const bool isAreaSelected = ImGui::MenuItem("Area", nullptr, editor.IsAreaSelectionEnabled);
                    requests.IsSelectionTargetToggled = (isObjectSelected && editor.IsAreaSelectionEnabled) ||
                        (isAreaSelected && !editor.IsAreaSelectionEnabled);
                    ImGui::EndMenu();
                }
            }
            ImGui::EndDisabled();
        }
        const std::string toolsLabel = std::string("TOOLS (F3) ") + (isToolsVisible ? "ON" : "OFF") + "###ToolsMode";
        const ImGuiStyle& style = ImGui::GetStyle();
        const float width = ImGui::CalcTextSize(toolsLabel.c_str(), nullptr, true).x + style.ItemSpacing.x * 2.0f;
        ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowWidth() - width - style.WindowPadding.x));
        requests.IsToolsToggled |= ModeToggle(toolsLabel, isToolsVisible, true);
    }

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
        ImGui::DockBuilderDockWindow(ImGui_ToolLayout::GetName(Panel::GameSettings), right);
        ImGui::DockBuilderDockWindow(ImGui_ToolLayout::GetName(Panel::ParticleEffects), right);
        ImGui::DockBuilderDockWindow(ImGui_ToolLayout::GetName(Panel::Cutscenes), right);
        ImGui::DockBuilderDockWindow(ImGui_ToolLayout::GetName(Panel::Animation), right);
        ImGui::DockBuilderDockWindow(ImGui_ToolLayout::GetName(Panel::UI), right);
        ImGui::DockBuilderDockWindow(ImGui_ToolLayout::GetName(Panel::PlayerPreferences), right);
        ImGui::DockBuilderDockWindow(ImGui_ToolLayout::GetName(Panel::EditorPreferences), right);
        for (Panel panel : {Panel::Camera, Panel::Lighting, Panel::Environment, Panel::Performance, Panel::EnemyCombat})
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

ImGui_ToolLayout::BarRequests ImGui_ToolLayout::Draw(bool isToolsVisible, const EditorStatus& editor, const std::function<void()>& drawMenus)
{
    BarRequests requests;
    if ((isToolsVisible || (editor.IsEnabled && editor.IsAvailable)) && ImGui::BeginMainMenuBar())
    {
        DrawWindowsMenu(isToolsVisible, requests);
        drawMenus();
        DrawModeToggles(isToolsVisible, editor, requests);
        ImGui::EndMainMenuBar();
    }
    const ImGuiID dockspaceId = ImHashStr("F3ToolDockSpace");
    const ImGuiViewport& viewport = *ImGui::GetMainViewport();
    if (!isToolsVisible || viewport.WorkSize.x <= 0.0f || viewport.WorkSize.y <= 0.0f)
    {
        if (ImGui::DockBuilderGetNode(dockspaceId))
        {
            ImGui::DockSpace(dockspaceId, {}, ImGuiDockNodeFlags_KeepAliveOnly);
        }
        return requests;
    }
    const bool isResetLayout = std::exchange(s_IsLayoutResetPending, false);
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
    return requests;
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
        open[static_cast<size_t>(Panel::GameSettings)] = windows.value("Settings (F3)###Game Settings (F3)", windows.value("Game Settings (F3)", false));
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
