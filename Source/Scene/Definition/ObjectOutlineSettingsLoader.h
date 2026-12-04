#pragma once

#include <string>
#include <nlohmann/json.hpp>
#include "Scene/Definition/ObjectOutlineSettings.h"

// assets/settings/rendering.json の outline 区画と ObjectOutlineSettings の変換。ファイルの読み書きと他の区画は RenderingSettingsLoader が行う。
namespace ObjectOutlineSettingsLoader
{
    // document は rendering.json 全体。defaults は全鍵必須で、各種類は差分だけを書き、書かない種類は defaults を使う。
    ObjectOutlineSettings Read(const nlohmann::json& document);
    // rendering.json を読み、outline 区画だけを取り出す。失敗時は false と message を返し、出力を変更しない。
    bool Load(ObjectOutlineSettings& settings, std::string& message);
#if defined(_DEBUG)
    // defaults との差分だけを書き戻す。
    void Write(nlohmann::ordered_json& document, const ObjectOutlineSettings& settings);
#endif
}
