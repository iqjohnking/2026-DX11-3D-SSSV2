#pragma once

#include "Graphics/Model/MeshBase.h"

struct HeightfieldGrid;

/// 高度図の格子から作る地面。頂点を共有し、隣接頂点の高さの差から滑らかな陰影用の法線を求める。
class HeightfieldMesh final : public MeshBase
{
public:
    /// 既存データを消してから作る。格子が 2×2 頂点未満、または高さデータ数が格子と一致しなければ空のまま false。
    bool Create(const HeightfieldGrid& grid);
};
