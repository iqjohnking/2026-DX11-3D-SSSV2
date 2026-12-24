#pragma once

#include <string>

struct HitVibrationSettings;

/// 命中時のゲームパッドの振動を hit_vibration.json から読み込む。
namespace HitVibrationSettingsLoader
{
    constexpr const char* kPath = "assets/settings/hit_vibration.json";
    /// 形式と値の範囲を検証し、成功時に outSettings へ格納する。
    bool Load(HitVibrationSettings& outSettings, std::string& message);
#if defined(_DEBUG)
    /// 読み込みと同じ検証を通った値だけを保存する。失敗時は元ファイルを保持する。
    bool Save(const HitVibrationSettings& settings, std::string& message);
#endif
}
