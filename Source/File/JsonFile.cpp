#include "File/JsonFile.h"

#include <fstream>
#include <stdexcept>
#include <system_error>

#include <Windows.h>

namespace
{
    template <typename JsonType>
    JsonType LoadAs(const std::filesystem::path& path)
    {
        std::ifstream stream(path, std::ios::binary);
        if (!stream)
        {
            throw std::runtime_error("Cannot open JSON file for reading.");
        }
        JsonType result = JsonType::parse(stream);
        if (stream.bad())
        {
            throw std::runtime_error("Cannot read JSON file.");
        }
        return result;
    }

    // シリアライズ済みの文字列を一時ファイルへ書き、完了後に置き換える。
    void SaveText(const std::filesystem::path& path, const std::string& text)
    {
        if (!path.parent_path().empty())
        {
            std::filesystem::create_directories(path.parent_path());
        }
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
            {
                throw std::system_error(static_cast<int>(GetLastError()), std::system_category(), "Cannot replace JSON file.");
            }
        }
        catch (...)
        {
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            throw;
        }
    }
}

nlohmann::json JsonFile::Load(const std::filesystem::path& path)
{
    return LoadAs<nlohmann::json>(path);
}

nlohmann::ordered_json JsonFile::LoadOrdered(const std::filesystem::path& path)
{
    return LoadAs<nlohmann::ordered_json>(path);
}

// シリアライズが成功してからファイルを作成する。
void JsonFile::Save(const std::filesystem::path& path, const nlohmann::ordered_json& value)
{
    SaveText(path, value.dump(4) + '\n');
}
