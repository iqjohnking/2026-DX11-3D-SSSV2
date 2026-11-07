#pragma once

#include <string>
#include <nlohmann/json.hpp>

struct CameraInteractionSettings;

// 場面の物体（関卡 JSON）と無人機の弾（rendering.json）が共用するカメラ設定の変換。
// 鍵の確認・必須項目・距離の範囲検証をここにまとめ、呼び出し側は 1 行で読み書きする。
namespace CameraInteractionSettingsLoader
{
    // 4 つの有効状態は必須。距離の上書きは任意だが、開始と終了は必ず組で指定する。
    void Read(const nlohmann::json& object, CameraInteractionSettings& settings, const std::string& context);
#if defined(_DEBUG)
    // 有効状態を書き、距離は上書きがある時だけ書く。
    void Write(nlohmann::ordered_json& object, const CameraInteractionSettings& settings);
#endif
}
