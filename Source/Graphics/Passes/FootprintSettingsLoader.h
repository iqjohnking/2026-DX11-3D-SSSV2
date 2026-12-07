#pragma once

#include <string>

struct FootprintSettings;

/// assets/settings/footprints.json を読み、検証に通った時だけ outSettings を有効な値で置き換える。
namespace FootprintSettingsLoader
{
    bool Load(FootprintSettings& outSettings, std::string& message);
#if defined(_DEBUG)
    /// 見た目の三つ（depth・rimHeight・darken）だけを書き換える。ほかの鍵はそのまま残す。
    bool SaveLook(const FootprintSettings& settings, std::string& message);
#endif
}
