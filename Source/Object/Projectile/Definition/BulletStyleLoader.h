#pragma once

#include <string>
#include <vector>
#include "Object/Projectile/Definition/BulletStyleSettings.h"

// 弾の外見の設定ファイルを読み込む。失敗時は false と鍵の位置を含む error を返し、出力を変更しない。
namespace BulletStyleLoader
{
    constexpr const char* kPath = "assets/settings/bullet_styles.json";

    // 種類は名前の順に並ぶ。並びの番号を描画時の StyleIndex に使う。
    bool Load(std::vector<BulletStyleSettings>& outStyles, std::string& error);
}
