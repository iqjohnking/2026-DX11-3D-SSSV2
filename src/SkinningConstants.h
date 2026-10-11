#pragma once

#include <cstddef>
#include "../shader/SkinningConstants.hlsli"

namespace SkinningConstants
{
    inline constexpr std::size_t kMaxBones = SKINNING_MAX_BONES;
    static_assert(kMaxBones > 0);
}
