#include "Tools/Editor/Rendering/ParticleEffectReferences.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string_view>
#include <tuple>

#include "File/AssetPath.h"
#include "Scene/Stage/StageWeather.h"

namespace
{
    // shortcut: 名前を手で写している。コードで新しくエフェクト名を直接使ったら、ここにも足す。
    struct CodeUser
    {
        const char* Effect;
        const char* File;
    };
    constexpr std::array<CodeUser, 4> kCodeUsers = {{
        {"RobotExplosion", "EnemyRobotBase.cpp"},
        {"RobotElectricArc", "EnemyRobotMelee.cpp"},
        {"RobotElectricCharge", "EnemyRobotMelee.cpp"},
        {"RobotElectricDischarge", "EnemyRobotElectricAttack.cpp"},
    }};

    // 値にエフェクト名を書く鍵。値が名前と一致したときだけ参照とみなし、効果音などの同名には触れない。
    constexpr std::array<std::string_view, 9> kEffectKeys = {
        "hitEffect", "killHitEffect", "muzzleEffect", "dustEffect", "rushEffect", "smokeEffect", "effect", "landing", "dash"};
    // 動作イベントは "Effect:<名前>" と書く。
    constexpr std::string_view kEventPrefix = "Effect:";

    // particles.json 以外で参照を探すフォルダー。
    constexpr std::array<const char*, 3> kSearchFolders = {"assets/settings", "assets/stage", "assets/cutscene"};

    struct JsonFileEntry
    {
        std::filesystem::path Path;
        // 一覧に出す「assets/...」の形。
        std::string Display;
    };

    std::vector<JsonFileEntry> ListJsonFiles()
    {
        std::vector<JsonFileEntry> files;
        for (const char* folder : kSearchFolders)
        {
            std::error_code error;
            const std::filesystem::path root = AssetPath::ResolveFilePath(folder);
            for (std::filesystem::recursive_directory_iterator it(root, error), end; !error && it != end; it.increment(error))
            {
                const std::filesystem::path& path = it->path();
                if (it->is_regular_file() && path.extension() == ".json" && path.filename() != "particles.json")
                {
                    files.push_back({path, std::string(folder) + "/" + path.lexically_relative(root).generic_string()});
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
    bool IsEffectKeyValue(const std::string& text, std::size_t quoteStart)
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
        return std::find(kEffectKeys.begin(), kEffectKeys.end(), key) != kEffectKeys.end();
    }

    // 参照している文字列の位置（引用符の内側の先頭と長さ）を並べる。
    std::vector<std::pair<std::size_t, std::size_t>> FindInText(const std::string& text, const std::string& name)
    {
        std::vector<std::pair<std::size_t, std::size_t>> found;
        const std::string quoted = "\"" + name + "\"";
        for (std::size_t at = text.find(quoted); at != std::string::npos; at = text.find(quoted, at + 1))
        {
            if (IsEffectKeyValue(text, at)) found.emplace_back(at + 1, name.size());
        }
        const std::string event = "\"" + std::string(kEventPrefix) + name + "\"";
        for (std::size_t at = text.find(event); at != std::string::npos; at = text.find(event, at + 1))
        {
            found.emplace_back(at + 1 + kEventPrefix.size(), name.size());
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
        if (error) std::filesystem::remove(temporary, error);
        return !error;
    }
}

const char* ParticleEffectReferences::FindCodeUser(const std::string& effectName)
{
    for (const CodeUser& user : kCodeUsers)
    {
        if (effectName == user.Effect) return user.File;
    }
    for (const StageWeatherType& weather : kStageWeatherTypes)
    {
        if (weather.ParticlePreset && effectName == weather.ParticlePreset) return "StageWeather.h";
    }
    return nullptr;
}

std::vector<std::string> ParticleEffectReferences::FindFileReferences(const std::string& effectName)
{
    std::vector<std::string> references;
    for (const JsonFileEntry& file : ListJsonFiles())
    {
        std::string text;
        if (!ReadText(file.Path, text)) continue;
        for (const auto& [offset, length] : FindInText(text, effectName))
        {
            (void)length;
            const auto line = std::count(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(offset), '\n') + 1;
            references.push_back(file.Display + ":" + std::to_string(line));
        }
    }
    return references;
}

bool ParticleEffectReferences::RenameInFiles(const std::map<std::string, std::string>& renames, std::vector<std::string>& outChangedFiles, std::string& error)
{
    error.clear();
    outChangedFiles.clear();
    for (const JsonFileEntry& file : ListJsonFiles())
    {
        std::string text;
        if (!ReadText(file.Path, text)) continue;
        // 文字列の中身だけを置き換えるので、書式・改行・BOM はそのまま残る。
        std::vector<std::tuple<std::size_t, std::size_t, const std::string*>> edits;
        for (const auto& [oldName, newName] : renames)
        {
            for (const auto& [offset, length] : FindInText(text, oldName))
            {
                edits.emplace_back(offset, length, &newName);
            }
        }
        if (edits.empty()) continue;

        std::sort(edits.begin(), edits.end(), [](const auto& a, const auto& b) { return std::get<0>(a) > std::get<0>(b); });
        for (const auto& [offset, length, newName] : edits)
        {
            text.replace(offset, length, *newName);
        }
        if (!WriteText(file.Path, text))
        {
            error = "Could not write " + file.Display + ".";
            return false;
        }
        outChangedFiles.push_back(file.Display);
    }
    return true;
}
