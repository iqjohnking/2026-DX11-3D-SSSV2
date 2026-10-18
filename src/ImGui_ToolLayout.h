#pragma once

#include <nlohmann/json.hpp>

// 開発用 ImGui ウィンドウのドッキング配置、開閉状態、配置の保存を扱う。
namespace ImGui_ToolLayout
{
    enum class Panel { Stage, Inspector, Camera, Lighting, Performance, Animation, Count };

    const char* GetName(Panel panel);
    bool& GetOpenState(Panel panel);
    // 各パネルより先に呼ぶ。非表示中もドッキング先を維持する。
    void Draw(bool visible);
    void Load(const nlohmann::json& settings);
    void Save(nlohmann::json& settings);
}
