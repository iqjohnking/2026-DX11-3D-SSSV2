#pragma once

#include <filesystem>
#include <string>
#include <string_view>

/// Windows の INI 読み取り。文字は ASCII または UTF-16LE のファイルを使用する。
/// ファイル・項目がない場合は既定値。数値・真偽値の不正な値も既定値に戻す。
/// 相対パスは作業ディレクトリを基準に絶対パスへ変換してから Windows API に渡す。
namespace IniFile
{
    std::wstring ReadString(
        const std::filesystem::path& path,
        std::wstring_view section,
        std::wstring_view key,
        std::wstring_view defaultValue = L"");
    int ReadInt(
        const std::filesystem::path& path,
        std::wstring_view section,
        std::wstring_view key,
        int defaultValue);
    float ReadFloat(
        const std::filesystem::path& path,
        std::wstring_view section,
        std::wstring_view key,
        float defaultValue);
    /// true/false、1/0、yes/no、on/off を大文字・小文字を区別せずに読む。
    bool ReadBool(
        const std::filesystem::path& path,
        std::wstring_view section,
        std::wstring_view key,
        bool isDefaultValue);
}
