#pragma once

#include "Graphics/Model/MeshBase.h"

struct HeightfieldGrid;

// 高度図の格子から作る地面。頂点を共有し、周囲の面の法線を平均して滑らかに陰影を付ける。
class HeightfieldMesh final : public MeshBase
{
public:
    // 再生成時は既存データを消去する。格子が 2×2 頂点未満なら空のまま false を返す。
    bool Create(const HeightfieldGrid& grid);
};
