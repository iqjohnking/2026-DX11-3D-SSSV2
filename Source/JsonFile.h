#pragma once

#include <filesystem>
#include <nlohmann/json.hpp>

// UTF-8 の JSON を読み書きする。失敗時は例外で呼び出し元へ通知する。
// 書き出しは統一して ordered_json を使う。鍵は追加した順に並び、float は JsonData::Number で最短表記にする。
namespace JsonFile
{
    nlohmann::json Load(const std::filesystem::path& path);
    // 既存ファイルの一部だけを書き換えて保存するときに使い、手書きの項目順を保つ。
    nlohmann::ordered_json LoadOrdered(const std::filesystem::path& path);
    void Save(const std::filesystem::path& path, const nlohmann::ordered_json& value);
}
