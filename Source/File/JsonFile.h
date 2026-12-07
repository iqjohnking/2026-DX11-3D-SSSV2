#pragma once

#include <filesystem>
#include <nlohmann/json.hpp>

/// UTF-8 の JSON を読み書きする。失敗時は例外で呼び出し元へ通知する。
/// 保存は ordered_json を受け取り、保持されている鍵の順で書き出す。数値の表記は JSON のシリアライザーが決める。
namespace JsonFile
{
    nlohmann::json Load(const std::filesystem::path& path);
    /// 既存ファイルの一部だけを書き換えて保存するときに使い、手書きの項目順を保つ。
    nlohmann::ordered_json LoadOrdered(const std::filesystem::path& path);
    /// 同じフォルダーに一時ファイルを書いてから対象を置き換える。失敗時は例外を投げる。
    void Save(const std::filesystem::path& path, const nlohmann::ordered_json& value);
}
