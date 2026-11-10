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
#if defined(_DEBUG)
    // 名前の一致する種類を、defaults との差分で書き戻す。検証を通らなければ保存しない。
    bool Save(const std::vector<BulletStyleSettings>& styles, std::string& error);
#endif
}
