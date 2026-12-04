#pragma once

#include <string>
#include <nlohmann/json.hpp>
#include "Object/Character/Lucian/Data/LucianRenderingSettings.h"

// assets/settings/rendering.json の lucian 区画と LucianRenderingSettings の変換。ファイルの読み書きと他の区画は RenderingSettingsLoader が行う。
namespace LucianRenderingSettingsLoader
{
    // document は rendering.json 全体。
    LucianRenderingSettings Read(const nlohmann::json& document);
    // rendering.json を読み、lucian 区画だけを取り出す。失敗時は false と message を返し、出力を変更しない。
    bool Load(LucianRenderingSettings& settings, std::string& message);
#if defined(_DEBUG)
    void Write(nlohmann::ordered_json& document, const LucianRenderingSettings& settings);
#endif
}
