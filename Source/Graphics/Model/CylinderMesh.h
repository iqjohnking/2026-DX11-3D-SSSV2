#pragma once

#include "Graphics/Model/MeshBase.h"

// 原点を中心とする直立円柱。側面と上下のふたを生成する。
class CylinderMesh final : public MeshBase
{
public:
    // 再生成時は既存データを消去する。不正な寸法では空のまま false を返す。
    bool Create(float radius, float height, unsigned int segments = 32);
};
