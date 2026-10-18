#pragma once

#include <cstddef>
#include <vector>

#include "ParticleEmitterSettings.h"

// 一種類の粒子設定と、手動発射一回分の個数。
struct ParticleEffectLayerData
{
    ParticleEmitterSettings Settings;
    std::size_t BurstCount = 0;
};

// 爆発などを複数レイヤーで構成する。再生状態は保持しない。
struct ParticleEffectData
{
    std::vector<ParticleEffectLayerData> Layers;
};
