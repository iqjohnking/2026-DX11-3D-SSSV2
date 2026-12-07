#pragma once

#include <string>
#include <vector>
#include "Graphics/Bullets/BulletStyleSettings.h"

/// 弾の外見設定を読み込む。失敗時は false と理由を返し、出力を変更しない。
namespace BulletStyleLoader
{
    constexpr const char* kPath = "assets/settings/bullet_styles.json";

    /// 種類は名前の順に並ぶ。並びの番号を描画時の StyleIndex に使う。
    bool Load(std::vector<BulletStyleSettings>& outStyles, std::string& error);
#if defined(_DEBUG)
    /// 渡された種類を名前で追加または更新し、defaults との差分を保存する。渡された種類の検証に失敗した場合は書き込まない。
    bool Save(const std::vector<BulletStyleSettings>& styles, std::string& error);
#endif
}
