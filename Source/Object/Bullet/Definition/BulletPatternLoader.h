#pragma once

#include <map>
#include <string>
#include "Object/Bullet/Definition/BulletPatternSettings.h"

/// 弾のパターン設定を読み込む。失敗時は false と理由を返し、出力を変更しない。
namespace BulletPatternLoader
{
    constexpr const char* kPath = "assets/settings/bullet_patterns.json";

    /// 名前のパターンを defaults と合わせて読む。
    bool Load(const std::string& name, BulletPatternSettings& outPattern, std::string& error);
#if defined(_DEBUG)
    /// 編集画面用。全パターンを名前で引ける形で読む。outDefaults は新しいパターンの初期値になる。
    bool LoadAll(std::map<std::string, BulletPatternSettings>& outPatterns, BulletPatternSettings& outDefaults, std::string& error);
    /// 渡されたパターンだけをファイルに残し、defaults との差分を保存する。項目の検証に失敗したら保存しない。
    /// 名前には map の鍵を使い、値の Name は見ない。
    bool SaveAll(const std::map<std::string, BulletPatternSettings>& patterns, std::string& error);
#endif
}
