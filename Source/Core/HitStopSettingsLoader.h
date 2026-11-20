#pragma once

#include <string>

struct HitStopSettings;

namespace HitStopSettingsLoader
{
    constexpr const char* kPath = "assets/settings/hit_stop.json";
    bool Load(HitStopSettings& outSettings, std::string& message);
#if defined(_DEBUG)
    // 読み込みと同じ検証を通った値だけを保存する。失敗時は元ファイルを保持する。
    bool Save(const HitStopSettings& settings, std::string& message);
#endif
}
