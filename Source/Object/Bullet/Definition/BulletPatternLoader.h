#pragma once

#include <string>
#include <vector>
#include "Object/Bullet/Definition/BulletPatternSettings.h"

/// 弾のパターン設定を読み込む。失敗時は false と理由を返し、出力を変更しない。
namespace BulletPatternLoader
{
    constexpr const char* kPath = "assets/settings/bullet_patterns.json";

    /// 名前のパターンを defaults と合わせて読む。
    bool Load(const std::string& name, BulletPatternSettings& outPattern, std::string& error);
#if defined(_DEBUG)
    /// 編集画面用。全パターンをファイルの順に読む。
    bool LoadAll(std::vector<BulletPatternSettings>& outPatterns, std::string& error);
    /// 渡されたパターンを名前で追加または更新し、defaults との差分を保存する。渡された項目の検証に失敗したら保存しない。
    bool SaveAll(const std::vector<BulletPatternSettings>& patterns, std::string& error);
#endif
}
