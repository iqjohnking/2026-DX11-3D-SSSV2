#pragma once

#include <string>

struct GameplayCameraSettings;

namespace GameplayCameraSettingsLoader
{
    constexpr const char* kPath = "assets/settings/gameplay_camera.json";
    bool Load(GameplayCameraSettings& outSettings, std::string& message);
#if defined(_DEBUG)
    // 読み込みと同じ検証を通った値だけを保存する。失敗時は元ファイルを保持する。
    bool Save(const GameplayCameraSettings& settings, std::string& message);
#endif
}
