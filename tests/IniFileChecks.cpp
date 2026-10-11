#include "IniFile.h"

#include <cassert>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace
{
    void WriteUnicode(const std::filesystem::path& path, const std::wstring& text)
    {
        static_assert(sizeof(wchar_t) == 2);
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        stream.exceptions(std::ios::failbit | std::ios::badbit);
        const char bom[] = {static_cast<char>(0xff), static_cast<char>(0xfe)};
        stream.write(bom, sizeof(bom));
        stream.write(reinterpret_cast<const char*>(text.data()),
            static_cast<std::streamsize>(text.size() * sizeof(wchar_t)));
        stream.close();
    }
}

int main()
{
    // 検査用の設定は無視対象の build 内だけに作る。
    const auto directory = std::filesystem::current_path() / L"build" / L"IniFileChecks" / L"設定";
    std::filesystem::create_directories(directory);
    const auto path = directory / L"入力.ini";
    const std::wstring longValue(1500, L'X');
    WriteUnicode(path, L"; comment\r\n[Input]\r\nForward=W\r\nLabel=ルシアン\r\nEmpty=\r\nLong=" + longValue +
        L"\r\n[Settings]\r\nCount=42\r\nNegative=-12\r\nFloat=0.005\r\nExponent=1.25e2\r\n"
        L"True=TrUe\r\nFalse=FALSE\r\nOne=1\r\nZero=0\r\nYes=yes\r\nNo=no\r\nOn=on\r\nOff=off\r\n"
        L"BadInt=12abc\r\nOverflow=999999999999999999999\r\nBadFloat=0.5oops\r\nHugeFloat=1e99\r\n"
        L"NaN=nan\r\nInfinity=inf\r\nBadBool=maybe\r\nDecimalComma=0,5\r\nPaddedBool=  yes  \r\n");

    assert(IniFile::ReadString(path, L"Input", L"Forward") == L"W");
    assert(IniFile::ReadString(path, L"input", L"forward") == L"W");
    assert(IniFile::ReadString(path, L"Input", L"Label") == L"ルシアン");
    assert(IniFile::ReadString(path, L"Input", L"Empty", L"default").empty());
    assert(IniFile::ReadString(path, L"Input", L"Long") == longValue);
    assert(IniFile::ReadString(path, L"Input", L"Missing", L"default") == L"default");
    assert(IniFile::ReadString(path, L"Missing", L"Key", L"default") == L"default");
    assert(IniFile::ReadString(path, L"Input", L"Missing", longValue) == longValue);
    // 相対パスでも Windows ディレクトリに読み取り先が変わらない。
    assert(IniFile::ReadString(std::filesystem::relative(path), L"Input", L"Forward") == L"W");

    assert(IniFile::ReadInt(path, L"Settings", L"Count", 3) == 42);
    assert(IniFile::ReadInt(path, L"Settings", L"Negative", 3) == -12);
    assert(IniFile::ReadFloat(path, L"Settings", L"Float", 3.0f) == 0.005f);
    assert(IniFile::ReadFloat(path, L"Settings", L"Exponent", 3.0f) == 125.0f);
    for (const auto key : {L"True", L"One", L"Yes", L"On", L"PaddedBool"})
        assert(IniFile::ReadBool(path, L"Settings", key, false));
    for (const auto key : {L"False", L"Zero", L"No", L"Off"})
        assert(!IniFile::ReadBool(path, L"Settings", key, true));
    for (const auto key : {L"BadInt", L"Overflow", L"Missing"})
        assert(IniFile::ReadInt(path, L"Settings", key, 7) == 7);
    for (const auto key : {L"BadFloat", L"HugeFloat", L"NaN", L"Infinity", L"DecimalComma", L"Missing"})
        assert(IniFile::ReadFloat(path, L"Settings", key, 7.0f) == 7.0f);
    assert(IniFile::ReadBool(path, L"Settings", L"BadBool", true));
    assert(!IniFile::ReadBool(path, L"Settings", L"BadBool", false));
    assert(IniFile::ReadInt(path, L"Input", L"Empty", 7) == 7);

    const auto missing = directory / L"not-created.ini";
    assert(!std::filesystem::exists(missing));
    assert(IniFile::ReadString(missing, L"Input", L"Forward", L"W") == L"W");
    assert(IniFile::ReadInt(missing, L"Settings", L"Count", 7) == 7);
    assert(IniFile::ReadFloat(missing, L"Settings", L"Float", 7.0f) == 7.0f);
    assert(IniFile::ReadBool(missing, L"Settings", L"True", true));
    assert(!std::filesystem::exists(missing));

    const auto asciiPath = directory / L"ascii.ini";
    {
        std::ofstream stream(asciiPath, std::ios::binary | std::ios::trunc);
        stream.exceptions(std::ios::failbit | std::ios::badbit);
        stream << "[Input]\r\nForward=W\r\n";
    }
    assert(IniFile::ReadString(asciiPath, L"Input", L"Forward") == L"W");
    bool rejected = false;
    try
    {
        IniFile::ReadString(path, L"Input", L"");
    }
    catch (const std::invalid_argument&)
    {
        rejected = true;
    }
    assert(rejected);
    std::cout << "INI reading checks passed.\n";
}
