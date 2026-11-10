#pragma once

#include <string>
#include <vector>
#include "Object/Projectile/Definition/BulletPatternSettings.h"

// 弾のパターンの設定ファイルを読み込む。失敗時は false と鍵の位置を含む error を返し、出力を変更しない。
namespace BulletPatternLoader
{
    constexpr const char* kPath = "assets/settings/bullet_patterns.json";

    // 名前のパターンを defaults と合わせて読む。
    bool Load(const std::string& name, BulletPatternSettings& outPattern, std::string& error);
#if defined(_DEBUG)
    // 編集画面用。全パターンをファイルの順に読む。
    bool LoadAll(std::vector<BulletPatternSettings>& outPatterns, std::string& error);
    // 名前の一致するパターンを、defaults との差分で書き戻す。検証を通らなければ保存しない。
    bool SaveAll(const std::vector<BulletPatternSettings>& patterns, std::string& error);
#endif
}
