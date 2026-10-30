#pragma once

#include "Tools/Debug/DebugManager.h"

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
