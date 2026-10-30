#pragma once

#include <cstdint>
#include "Graphics/Model/Vertex3D.h"

// 共通の頂点属性に、最大四本の骨番号と正規化したウェイトを追加する。
struct SkinnedVertex3D
{
    Vertex3D Vertex;
    std::uint32_t BoneIndices[4]{};
    float BoneWeights[4]{};
};
