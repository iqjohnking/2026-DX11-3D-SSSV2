#pragma once

#include <map>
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
    /// 編集画面用。全種類を名前で引ける形で読む。outDefaults は新しい種類の初期値になる。
    bool LoadAll(std::map<std::string, BulletStyleSettings>& outStyles, BulletStyleSettings& outDefaults, std::string& error);
    /// 渡された種類だけをファイルに残し、defaults との差分を保存する。種類の数か値の検証に失敗した場合は書き込まない。
    /// 名前には map の鍵を使い、値の Name は見ない。
    bool SaveAll(const std::map<std::string, BulletStyleSettings>& styles, std::string& error);
#endif
}
