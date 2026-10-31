#pragma once

#include <string>
#include "Object/Projectile/Definition/BulletPatternSettings.h"

// 弾のパターンの設定ファイルを読み込む。失敗時は false と鍵の位置を含む error を返し、出力を変更しない。
namespace BulletPatternLoader
{
    constexpr const char* kPath = "assets/settings/bullet_patterns.json";

    // 名前のパターンを defaults と合わせて読む。
    bool Load(const std::string& name, BulletPatternSettings& outPattern, std::string& error);
}
