#pragma once

#include <cstddef>
#include <SimpleMath.h>

/// 各オブジェクトが持つ外観パラメーター。画像と既定材質はモデル側で共有する。
struct InstanceOverride
{
    // リニア RGB の乗算色。W は不透明度の倍率。白・1 で元の外観を維持する。
    DirectX::SimpleMath::Vector4 Tint{1.0f, 1.0f, 1.0f, 1.0f};
    // リニア RGB のフラッシュ色。W は混合率（0: 無効、1: この色）。
    DirectX::SimpleMath::Vector4 Flash{1.0f, 0.0f, 0.0f, 0.0f};
};
static_assert(sizeof(InstanceOverride) == 32);
static_assert(offsetof(InstanceOverride, Flash) == 16);
