#pragma once

#include <map>
#include <string>
#include <vector>

/// エフェクト名の参照先。名前を変えたときは設定ファイルの参照も書き換え、消す前には参照先を一覧にする。
namespace ParticleEffectReferences
{
    /// コードが名前で直接呼ぶエフェクトなら、そのファイル名を返す。名前の変更と削除はできない。該当しなければ nullptr。
    const char* FindCodeUser(const std::string& effectName);
    /// 設定ファイルでこのエフェクトを指す場所を「ファイル:行」で返す。読めないファイルとフォルダーも、説明を付けて返す。
    std::vector<std::string> FindFileReferences(const std::string& effectName);
    /// renames（旧名 -> 新名）どおりに設定ファイルの参照を書き換える。書き換えたファイルを outChangedFiles に返す。
    /// ファイルやフォルダーを一つでも読み書きできなければ、書き換えたファイルを元へ戻して false を返す。
    bool RenameInFiles(const std::map<std::string, std::string>& renames, std::vector<std::string>& outChangedFiles, std::string& error);
}
