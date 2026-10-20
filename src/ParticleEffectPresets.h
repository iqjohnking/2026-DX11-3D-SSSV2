#pragma once

#include <string>
#include "ParticleEffectData.h"

// assets/settings/particles.json の名前付き効果を読み込む。調整値は資料檔だけに置く。
namespace ParticleEffectPresets
{
    constexpr const char* kPath = "assets/settings/particles.json";

    // 失敗時は false と鍵の位置を含む error を返し、出力を変更しない。
    bool Load(const std::string& effectName, ParticleEffectData& outData, std::string& error);
}
