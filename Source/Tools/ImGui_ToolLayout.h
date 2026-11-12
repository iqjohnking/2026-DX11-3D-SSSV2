#pragma once

#include <nlohmann/json.hpp>

// 開発用 ImGui ウィンドウのドッキング配置、開閉状態、配置の保存を扱う。
namespace ImGui_ToolLayout
{
    enum class Panel { Stage, Inspector, Camera, Lighting, Performance, Animation, Rendering, Gizmos, Placement, Count };

    const char* GetName(Panel panel);
    bool& GetOpenState(Panel panel);
    // 各パネルより先に呼ぶ。非表示中もドッキング先を維持する。
    void Draw(bool isVisible);
    void Load(const nlohmann::json& settings);
    // 保存は既存の項目順を保つ ordered_json に書き込む。
    void Save(nlohmann::ordered_json& settings);
}
