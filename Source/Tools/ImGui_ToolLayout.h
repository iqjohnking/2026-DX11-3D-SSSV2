#pragma once

#include <nlohmann/json.hpp>

// 開発用 ImGui ウィンドウのドッキング配置、開閉状態、配置の保存を扱う。
namespace ImGui_ToolLayout
{
    enum class Panel { Stage, Inspector, Camera, Lighting, Performance, Animation, Gizmos, Depth, UI, Count };

    // 上端の列に出す F1 編集モードの状態。Operation と ClickHint は IsEnabled の間だけ使う。
    struct EditorStatus
    {
        // 今 F1 を切り替えられるか（遊びの画面でメニューが閉じている）。
        bool IsAvailable = false;
        bool IsEnabled = false;
        bool IsSimulating = false;
        // PLACE・MOVE の間は取消を出す。
        bool CanCancelOperation = false;
        bool IsAreaSelectionEnabled = false;
        const char* Operation = "";
        const char* ClickHint = "";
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
    // 各パネルより先に呼ぶ。F1 か F3 が有効な間は上端の列を出し、F3 の間だけパネルを並べる。非表示中もドッキング先を維持する。
    BarRequests Draw(bool isToolsVisible, const EditorStatus& editor);
    void Load(const nlohmann::json& settings);
    // 保存は既存の項目順を保つ ordered_json に書き込む。
    void Save(nlohmann::ordered_json& settings);
}
