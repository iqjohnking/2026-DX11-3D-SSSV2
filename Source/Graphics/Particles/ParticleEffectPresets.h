#pragma once

#include <string>
#include <vector>
#include <atomic>
#include "Graphics/Particles/ParticleEffectData.h"

// assets/settings/particles.json の名前付きエフェクトを読み込む。調整値は設定ファイルだけに置く。
namespace ParticleEffectPresets
{
    constexpr const char* kPath = "assets/settings/particles.json";

    // 失敗時は false と鍵の位置を含む error を返し、出力を変更しない。
    bool Preload(const std::string& effectName, const std::atomic_bool& cancelled, std::string& error);
    bool Load(const std::string& effectName, ParticleEffectData& outData, std::string& error);
#if defined(_DEBUG)
    // 編集パネルの選択肢用。effects に並ぶエフェクト名を名前順で返す。失敗時は false と error を返し、出力を変更しない。
    bool GetEffectNames(std::vector<std::string>& outNames, std::string& error);
#endif
}
