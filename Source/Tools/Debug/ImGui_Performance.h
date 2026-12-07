#pragma once

#include "Tools/Debug/DebugManager.h"

/// フレーム計測値と描画環境をデバッグ画面に表示する。
namespace ImGui_Performance
{
    void Draw(
        const FramePerformance& performance,
        float fps,
        UINT width,
        UINT height,
        const std::string& adapterName,
        bool canSaveSettings);
}
