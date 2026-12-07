#pragma once

#include <string>

struct GameplayCameraSettings;

/// ゲームプレイカメラの共通設定を読み書きする。
namespace GameplayCameraSettingsLoader
{
    constexpr const char* kPath = "assets/settings/gameplay_camera.json";
    bool Load(GameplayCameraSettings& outSettings, std::string& message);
#if defined(_DEBUG)
    /// 命中時の揺れと遮蔽の設定を、各項目の読み込みと同じ条件で検証してから保存する。失敗時は元ファイルを保持する。
    bool Save(const GameplayCameraSettings& settings, std::string& message);
#endif
}
