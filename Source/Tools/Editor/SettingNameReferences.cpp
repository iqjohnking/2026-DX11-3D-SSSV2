#include "Tools/Editor/SettingNameReferences.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <tuple>
#include <utility>

#include "File/AssetPath.h"

namespace
{
    using SettingNameReferences::Format;

    // 種類が範囲を限らないときに、参照を探すフォルダー。
    constexpr std::array<std::string_view, 3> kSearchFolders = {"assets/settings", "assets/stage", "assets/cutscene"};

    struct JsonFileEntry
    {
        std::filesystem::path Path;
        // 一覧に出す「assets/...」の形。
        std::string Display;
    };

    std::vector<JsonFileEntry> ListJsonFiles(const Format& format)
    {
        std::vector<JsonFileEntry> files;
        std::span<const std::string_view> folders = kSearchFolders;
        if (!format.Folder.empty())
        {
            folders = {&format.Folder, 1};
        }
        for (const std::string_view name : folders)
        {
            const std::string folder(name);
            std::error_code error;
            const std::filesystem::path root = AssetPath::ResolveFilePath(folder);
            for (std::filesystem::recursive_directory_iterator it(root, error), end; !error && it != end; it.increment(error))
            {
                const std::filesystem::path& path = it->path();
                if (it->is_regular_file() && path.extension() == ".json" && path.filename() != format.DefinitionFile)
                {
                    files.push_back({path, folder + "/" + path.lexically_relative(root).generic_string()});
                }
            }
        }
        return files;
    }

    bool ReadText(const std::filesystem::path& path, std::string& text)
    {
        std::ifstream stream(path, std::ios::binary);
        if (!stream) return false;
        text.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
        return true;
    }

    bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

    // quoteStart の "名前" が、参照の鍵の値になっているか。
    bool IsKeyValue(const Format& format, const std::string& text, std::size_t quoteStart)
    {
        std::size_t index = quoteStart;
        while (index > 0 && IsSpace(text[index - 1])) --index;
        if (index == 0 || text[index - 1] != ':') return false;
        --index;
        while (index > 0 && IsSpace(text[index - 1])) --index;
        if (index == 0 || text[index - 1] != '"') return false;
        const std::size_t keyEnd = index - 1;
        const std::size_t keyStart = text.rfind('"', keyEnd - 1);
        if (keyStart == std::string::npos) return false;
        const std::string_view key(text.data() + keyStart + 1, keyEnd - keyStart - 1);
        return std::find(format.Keys.begin(), format.Keys.end(), key) != format.Keys.end();
    }

    // 参照している文字列の位置（引用符の内側の先頭と長さ）を並べる。
    std::vector<std::pair<std::size_t, std::size_t>> FindInText(const Format& format, const std::string& text, const std::string& name)
    {
        std::vector<std::pair<std::size_t, std::size_t>> found;
        const std::string quoted = "\"" + name + "\"";
        for (std::size_t at = text.find(quoted); at != std::string::npos; at = text.find(quoted, at + 1))
        {
            if (IsKeyValue(format, text, at)) found.emplace_back(at + 1, name.size());
        }
        if (!format.EventPrefix.empty())
        {
            const std::string event = "\"" + std::string(format.EventPrefix) + name + "\"";
            for (std::size_t at = text.find(event); at != std::string::npos; at = text.find(event, at + 1))
            {
                found.emplace_back(at + 1 + format.EventPrefix.size(), name.size());
            }
        }
        std::sort(found.begin(), found.end());
        return found;
    }

    // 同じフォルダーの一時ファイルに書いてから置き換え、書き損じで元のファイルを壊さない。
    bool WriteText(const std::filesystem::path& path, const std::string& text)
    {
        std::filesystem::path temporary = path;
        temporary += ".tmp";
        {
            std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
            if (!stream.write(text.data(), static_cast<std::streamsize>(text.size()))) return false;
        }
        std::error_code error;
        std::filesystem::rename(temporary, path, error);
        if (!error) return true;

        // 消す側の結果で、置き換えの失敗を上書きしない。
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        return false;
    }
}

std::vector<std::string> SettingNameReferences::FindFileReferences(const Format& format, const std::string& name)
{
    std::vector<std::string> references;
    for (const JsonFileEntry& file : ListJsonFiles(format))
    {
        std::string text;
        if (!ReadText(file.Path, text)) continue;
        for (const auto& [offset, length] : FindInText(format, text, name))
        {
            (void)length;
            const auto line = std::count(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(offset), '\n') + 1;
            references.push_back(file.Display + ":" + std::to_string(line));
        }
    }
    return references;
}

bool SettingNameReferences::RenameInFiles(const Format& format, const std::map<std::string, std::string>& renames,
    std::vector<std::string>& outChangedFiles, std::string& error)
{
    error.clear();
    outChangedFiles.clear();
    if (renames.empty()) return true;

    // 途中で書けなければ、書き換えたファイルを元へ戻す。新旧の名前が混ざった状態を残さない。
    std::vector<std::pair<std::filesystem::path, std::string>> originals;
    for (const JsonFileEntry& file : ListJsonFiles(format))
    {
        std::string text;
        if (!ReadText(file.Path, text)) continue;
        // 文字列の中身だけを置き換えるので、書式・改行・BOM はそのまま残る。
        std::vector<std::tuple<std::size_t, std::size_t, const std::string*>> edits;
        for (const auto& [oldName, newName] : renames)
        {
            for (const auto& [offset, length] : FindInText(format, text, oldName))
            {
                edits.emplace_back(offset, length, &newName);
            }
        }
        if (edits.empty()) continue;

        const std::string original = text;
        std::sort(edits.begin(), edits.end(), [](const auto& a, const auto& b) { return std::get<0>(a) > std::get<0>(b); });
        for (const auto& [offset, length, newName] : edits)
        {
            text.replace(offset, length, *newName);
        }
        if (!WriteText(file.Path, text))
        {
            error = "Could not write " + file.Display + ".";
            for (const auto& [path, content] : originals)
            {
                if (!WriteText(path, content))
                {
                    error += " Could not restore " + path.generic_string() + ".";
                }
            }
            outChangedFiles.clear();
            return false;
        }
        originals.emplace_back(file.Path, original);
        outChangedFiles.push_back(file.Display);
    }
    return true;
}
