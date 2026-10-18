#include "JsonFile.h"

#include <Windows.h>
#include <fstream>
#include <stdexcept>
#include <system_error>

nlohmann::json JsonFile::Load(const std::filesystem::path& path)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream)
        throw std::runtime_error("Cannot open JSON file for reading.");
    nlohmann::json result = nlohmann::json::parse(stream);
    if (stream.bad())
        throw std::runtime_error("Cannot read JSON file.");
    return result;
}

void JsonFile::Save(const std::filesystem::path& path, const nlohmann::json& value)
{
    // シリアライズが成功してからファイルを作成する。
    const std::string text = value.dump(4) + '\n';
    if (!path.parent_path().empty())
        std::filesystem::create_directories(path.parent_path());
    std::filesystem::path temporary = path;
    temporary += L".tmp." + std::to_wstring(GetCurrentProcessId());
    try
    {
        {
            std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
            stream.exceptions(std::ios::failbit | std::ios::badbit);
            stream.write(text.data(), static_cast<std::streamsize>(text.size()));
            stream.close();
        }
        // 書き込み完了後に置き換え、保存失敗で既存データを壊さない。
        if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Cannot replace JSON file.");
    }
    catch (...)
    {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw;
    }
}
