#pragma once

#include <cstdint>
#include <memory>
#include "Graphics/Bullets/BulletStyleSettings.h"

class Shader;
class StaticModel;

/// 弾種ごとに共有する描画資源。
struct BulletAppearance
{
    std::shared_ptr<const StaticModel> Model;
    std::shared_ptr<const Shader> ModelShader;
    bool IsAvailable = false;
    /// 光弾の描画設定を参照するためのインデックス。
    std::uint32_t OrbStyleIndex = 0;
    BulletBlendMode BlendMode = BulletBlendMode::Opaque;
};
