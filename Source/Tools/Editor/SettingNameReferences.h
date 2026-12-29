#pragma once

#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/// 設定ファイルに書いた名前の参照先。名前を変えたときは参照も書き換え、消す前には参照先を一覧にする。
namespace SettingNameReferences
{
    /// 名前の種類ごとに違う、参照の書かれ方。
    struct Format
    {
        /// 値に名前を書く鍵。値が名前と一致したときだけ参照とみなし、ほかの同名には触れない。
        std::span<const std::string_view> Keys;
        /// 動作イベントに「接頭辞 + 名前」と書く種類の接頭辞。書かない種類なら空。
        std::string_view EventPrefix;
        /// 名前を定義しているファイル名。参照を探す対象から外す。
        std::string_view DefinitionFile;
        /// 名前が一つのフォルダーの中だけで通じる種類の、「assets/...」で始まるフォルダー。空なら設定ファイル全体から探す。
        std::string_view Folder;
    };

    /// 中を確かめられなかった場所に付ける説明。
    inline constexpr const char* kUnreadableNote = " (could not be read, so it may use this name)";

    /// 設定ファイルでこの名前を指す場所を「ファイル:行」で返す。
    /// 読めないファイルとフォルダーも、使っているか分からないので kUnreadableNote を付けて返す。
    std::vector<std::string> FindFileReferences(const Format& format, const std::string& name);
    /// renames（旧名 -> 新名）どおりに設定ファイルの参照を書き換える。書き換えたファイルを outChangedFiles に返す。
    /// ファイルやフォルダーを一つでも読み書きできなければ、書き換えたファイルを元へ戻して false を返す。
    bool RenameInFiles(const Format& format, const std::map<std::string, std::string>& renames,
        std::vector<std::string>& outChangedFiles, std::string& error);
}
