#pragma once

#include <string>

struct HitStopSettings;

/// 命中時の停止時間を hit_stop.json から読み込む。
namespace HitStopSettingsLoader
{
    constexpr const char* kPath = "assets/settings/hit_stop.json";
    /// 形式と停止時間を検証し、成功時に outSettings へ格納する。
    bool Load(HitStopSettings& outSettings, std::string& message);
#if defined(_DEBUG)
    /// 読み込みと同じ検証を通った値だけを保存する。失敗時は元ファイルを保持する。
    bool Save(const HitStopSettings& settings, std::string& message);
#endif
}
