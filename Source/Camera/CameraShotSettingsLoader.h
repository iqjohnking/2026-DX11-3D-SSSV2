#pragma once

#include <map>
#include <string>
#include <vector>
#include "Camera/GameplayCameraSettings.h"

using CameraShotPresets = std::map<std::string, CameraShotSettings, std::less<>>;

namespace CameraShotSettingsLoader
{
    inline constexpr const char* kPath = "assets/settings/camera_shots.json";
    bool Load(CameraShotPresets& presets, std::string& error);
#if defined(_DEBUG)
    /// renames（保存済みの名前 -> 新しい名前）があれば、設定ファイルのイベントの参照も書き換える。
    bool Save(const CameraShotPresets& presets, const std::map<std::string, std::string>& renames, std::string& error);
    /// 設定ファイルでこの運鏡を使うイベントの場所を users に入れる。読めなければ false。
    bool FindUsers(const std::string& name, std::vector<std::string>& users, std::string& error);
#endif
}
