#pragma once

#include <filesystem>
#include <nlohmann/json.hpp>

// UTF-8 の JSON を読み書きする。失敗時は例外で呼び出し元へ通知する。
namespace JsonFile
{
    nlohmann::json Load(const std::filesystem::path& path);
    void Save(const std::filesystem::path& path, const nlohmann::json& value);
}
