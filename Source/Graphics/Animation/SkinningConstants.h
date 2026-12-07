#pragma once

#include <cstddef>
#include "shader/SkinningConstants.hlsli"

/// CPU と HLSL の骨行列配列で共有する上限。
namespace SkinningConstants
{
    inline constexpr std::size_t kMaxBones = SKINNING_MAX_BONES;
    static_assert(kMaxBones > 0);
}
