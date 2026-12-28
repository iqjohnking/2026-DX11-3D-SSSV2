#pragma once

#include <functional>

#include <nlohmann/json.hpp>

/// 開発用 ImGui ウィンドウのドッキング配置、開閉状態、配置の保存を扱う。
namespace ImGui_ToolLayout
{
    enum class Panel { Stage, Inspector, Camera, Lighting, Performance, Animation, Depth, UI, GameSettings, ParticleEffects, MovementDebug, Cutscenes, Environment, PlayerPreferences, EditorPreferences, EnemyCombat, Count };

    // 上端の列に出す F1 編集モードの状態。Operation と ClickHint は IsEnabled の間だけ使う。
    struct EditorStatus
    {
        // 今 F1 を切り替えられるか（遊びの画面でメニューが閉じている）。
        bool IsAvailable = false;
        bool IsEnabled = false;
        bool IsSimulating = false;
        bool IsWaitingForEditorCamera = false;
        // PLACE・MOVE の間は取消を出す。
        bool CanCancelOperation = false;
        bool IsAreaSelectionEnabled = false;
        const char* Operation = "";
        const char* ClickHint = "";
        // CanCancelOperation の間だけ使う。
        const char* CancelLabel = "";
    };
    // 上端の列でクリックされた切替。呼び出し側が次の更新で反映する。
    struct BarRequests
    {
        bool IsEditorToggled = false;
        bool IsToolsToggled = false;
        bool IsOperationCancelled = false;
        bool IsSelectionTargetToggled = false;
    };

    const char* GetName(Panel panel);
    bool& GetOpenState(Panel panel);
    /// パネルより先に呼び、編集モードかツール表示中なら上部のメニューを描く。ツールを隠している間も既存のドッキング先を維持する。
    /// drawMenus は Windows の右に並べるメニュー（Scenes、Gizmos）を描く。
    BarRequests Draw(bool isToolsVisible, const EditorStatus& editor, const std::function<void()>& drawMenus);
    void Load(const nlohmann::json& settings);
    /// ドッキング配置と各パネルの開閉状態を、渡された設定 JSON に書き込む。
    void Save(nlohmann::ordered_json& settings);
}
