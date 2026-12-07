#pragma once

#include <string>
#include <nlohmann/json.hpp>

struct CameraInteractionSettings;

/// ステージの物体と Lucian の子機弾（lucian.json）が共用するカメラ設定の読み書き。
/// 読み込み時に鍵と距離範囲を検証する。呼び出し側が用途ごとの制限を加える。
namespace CameraInteractionSettingsLoader
{
    /// 4 つの有効状態は必須。距離の上書きは任意だが、開始と終了は必ず組で指定する。
    void Read(const nlohmann::json& object, CameraInteractionSettings& settings, const std::string& context);
#if defined(_DEBUG)
    /// 有効状態を書き、距離は上書きがある時だけ書く。
    void Write(nlohmann::ordered_json& object, const CameraInteractionSettings& settings);
#endif
}
