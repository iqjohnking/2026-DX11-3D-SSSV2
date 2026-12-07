#pragma once

#include <filesystem>
#include <string>

/// 相対パスを UTF-8 の絶対パスへ解決する。ファイルの存在や読み取り可否は確認しない。
/// assets/... は SSS_ASSET_ROOT（開発時に VS が設定する素材の場所）を基準にし、未指定なら EXE 横の assets を使う。
/// それ以外の相対パスは EXE のある場所を基準にする。絶対パスは形式だけを整える。
namespace AssetPath
{
    /// UTF-8 のパスを正規化する。ファイルの存在は調べない。
    /// @param[in] path 解決対象の UTF-8 パス。
    /// @param[out] normalized 成功時に UTF-8 の絶対パスを返す。失敗時は空。
    /// @param[out] error 失敗理由。成功時は空。
    /// @return 絶対パスへ解決できたときに true。
    bool Resolve(const std::string& path, std::string& normalized, std::string& error);
    /// 解決して std::filesystem::path で返す。失敗時は例外を投げる。
    std::filesystem::path ResolveFilePath(const std::string& path);
}
