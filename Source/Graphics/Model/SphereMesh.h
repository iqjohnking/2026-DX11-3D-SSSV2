#pragma once

#include "Graphics/Model/MeshBase.h"

/// 原点を中心とする球。法線は滑らかにつなぐ。
class SphereMesh final : public MeshBase
{
public:
    /// 既存データを消してから作る。半径は有限の正の値、経度方向は 3 分割以上、緯度方向は 2 分割以上が必要。無効なら空のまま false。
    bool Create(float radius, unsigned int slices = 16, unsigned int stacks = 12);
};
