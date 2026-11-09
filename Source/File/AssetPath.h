#pragma once

#include <filesystem>
#include <string>

// 相対パスを、実際に開ける UTF-8 の絶対パスへ解決する。GPU や資源の管理には依存しない。
// assets/... は SSS_ASSET_ROOT（開発時に VS が設定する素材の場所）を基準にし、未指定なら EXE 横の assets を使う。
// それ以外の相対パスは EXE のある場所を基準にする。絶対パスは形式だけを整える。
namespace AssetPath
{
    bool Resolve(const std::string& path, std::string& normalized, std::string& error);
    // 解決して std::filesystem::path で返す。失敗時は例外を投げる。
    std::filesystem::path ResolveFilePath(const std::string& path);
}
