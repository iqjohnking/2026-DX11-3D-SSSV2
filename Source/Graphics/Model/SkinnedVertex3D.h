#pragma once

#include <cstdint>
#include "Graphics/Model/Vertex3D.h"

/// 共通の頂点属性に、最大四本の骨番号とウェイトを追加する。読み込み時に、影響のある頂点のウェイトを正規化する。
struct SkinnedVertex3D
{
    Vertex3D Vertex;
    std::uint32_t BoneIndices[4]{};
    float BoneWeights[4]{};
};
