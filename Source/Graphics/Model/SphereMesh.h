#pragma once

#include "Graphics/Model/MeshBase.h"

// 原点を中心とする球。法線は滑らかにつなぐ。
class SphereMesh final : public MeshBase
{
public:
    // 再生成時は既存データを消去する。不正な寸法では空のまま false を返す。
    bool Create(float radius, unsigned int slices = 16, unsigned int stacks = 12);
};
