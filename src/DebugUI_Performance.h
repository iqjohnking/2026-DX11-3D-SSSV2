#pragma once

#include "DebugManager.h"

namespace DebugUI_Performance
{
    void Draw(
        const FramePerformance& performance,
        float fps,
        DebugManager::ViewMode& viewMode,
        float& normalLength,
        UINT width,
        UINT height,
        const std::string& adapterName,
        bool canSaveSettings);
}
