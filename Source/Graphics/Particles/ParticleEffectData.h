#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "Graphics/Particles/ParticleEmitterSettings.h"

// 発射元の作成に使う素材、数値設定、手動発射一回分の個数。
struct ParticleEffectLayerData
{
    // particles.json の layers の名前。Debug の再読込で、同じ層から作った発射元を探す。
    std::string Name;
    // 必須の素材は数値設定から分離し、作成時にだけ読み込む。
    std::vector<std::string> TexturePaths;
    // facing が mesh の層だけが使う低モデル。それ以外は空。
    std::string MeshPath;
    ParticleEmitterSettings Settings;
    std::size_t BurstCount = 0;
};

// 爆発などを複数レイヤーで構成する。再生状態は保持しない。
struct ParticleEffectData
{
    std::vector<ParticleEffectLayerData> Layers;
    // true は開始時の発射に続けて、止められるまで各層の連続発射を行う。false は開始時の発射だけ。
    bool IsLooping = false;
};
