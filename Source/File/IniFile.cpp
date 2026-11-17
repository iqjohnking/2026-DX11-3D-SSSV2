#include "File/IniFile.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <vector>

#include <Windows.h>

namespace
{
    std::wstring_view Trim(std::wstring_view value)
    {
        const std::wstring_view::size_type first = value.find_first_not_of(L" \t\r\n");
        if (first == std::wstring_view::npos)
        {
            return {};
        }
        const std::wstring_view::size_type last = value.find_last_not_of(L" \t\r\n");
        return value.substr(first, last - first + 1);
    }

    template<typename T>
    T ReadNumber(
        const std::filesystem::path& path,
        std::wstring_view section,
        std::wstring_view key,
        T defaultValue)
    {
        std::wistringstream stream(IniFile::ReadString(path, section, key));
        // OS の表示言語によらず、小数点は '.' とする。
        stream.imbue(std::locale::classic());
        T value{};
        if (!(stream >> value))
        {
            return defaultValue;
        }
        stream >> std::ws;
        // '12abc' のように数値の後ろに余計な文字がある場合は受け入れない。
        if (stream.eof())
        {
            return value;
        }
        return defaultValue;
    }
}

std::wstring IniFile::ReadString(
    const std::filesystem::path& path,
    std::wstring_view section,
    std::wstring_view key,
    std::wstring_view defaultValue)
{
    if (path.empty() || section.empty() || key.empty())
    {
        throw std::invalid_argument("INI path, section and key must not be empty.");
    }
    // Win32 に相対パスを渡すと Windows ディレクトリが基準になるため、ここで絶対化する。
    const std::filesystem::path absolutePath = std::filesystem::absolute(path);
    const std::wstring sectionText(section);
    const std::wstring keyText(key);
    const std::wstring defaultText(defaultValue);
    std::vector<wchar_t> buffer(256);
    for (;;)
    {
        const DWORD length = GetPrivateProfileStringW(
            sectionText.c_str(),
            keyText.c_str(),
            defaultText.c_str(),
            buffer.data(),
            static_cast<DWORD>(buffer.size()),
            absolutePath.c_str());
        if (length < buffer.size() - 1)
        {
            return std::wstring(buffer.data(), length);
        }
        // 固定長のバッファで長い値を途中まで返さない。
        if (buffer.size() > std::numeric_limits<DWORD>::max() / 2)
        {
            throw std::length_error("INI value is too long.");
        }
        buffer.resize(buffer.size() * 2);
    }
}

int IniFile::ReadInt(
    const std::filesystem::path& path,
    std::wstring_view section,
    std::wstring_view key,
    int defaultValue)
{
    return ReadNumber<int>(path, section, key, defaultValue);
}

float IniFile::ReadFloat(
    const std::filesystem::path& path,
    std::wstring_view section,
    std::wstring_view key,
    float defaultValue)
{
    const float value = ReadNumber<float>(path, section, key, defaultValue);
    if (std::isfinite(value))
    {
        return value;
    }
    return defaultValue;
}

bool IniFile::ReadBool(
    const std::filesystem::path& path,
    std::wstring_view section,
    std::wstring_view key,
    bool isDefaultValue)
{
    const std::wstring text = ReadString(path, section, key);
    const std::wstring_view trimmed = Trim(text);
    std::wstring value(trimmed);
    std::transform(
        value.begin(),
        value.end(),
        value.begin(),
        [](wchar_t character)
    {
        if (character >= L'A' && character <= L'Z')
        {
            return static_cast<wchar_t>(character + (L'a' - L'A'));
        }
        return character;
    });
    if (value == L"true" || value == L"1" || value == L"yes" || value == L"on")
    {
        return true;
    }
    if (value == L"false" || value == L"0" || value == L"no" || value == L"off")
    {
        return false;
    }
    return isDefaultValue;
}
