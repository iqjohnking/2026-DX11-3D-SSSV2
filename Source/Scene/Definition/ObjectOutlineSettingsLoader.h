#pragma once

#include <string>
#include <nlohmann/json.hpp>
#include "Scene/Definition/ObjectOutlineSettings.h"

/// rendering.json の outline 区画を ObjectOutlineSettings と相互変換する。ファイルの読み書きは RenderingSettingsLoader が行う。
namespace ObjectOutlineSettingsLoader
{
    /// rendering.json 全体を受け取る。defaults は全項目が必須で、種類別の値は差分で指定する。
    /// 種類別の指定がなければ defaults を使う。stageDoor だけは stagePlatform の値を使う。
    ObjectOutlineSettings Read(const nlohmann::json& document);
    /// rendering.json を読み、outline 区画だけを取り出す。失敗時は false と message を返し、出力を変更しない。
    bool Load(ObjectOutlineSettings& settings, std::string& message);
#if defined(_DEBUG)
    /// defaults との差分だけを書き戻す。
    void Write(nlohmann::ordered_json& document, const ObjectOutlineSettings& settings);
#endif
}
