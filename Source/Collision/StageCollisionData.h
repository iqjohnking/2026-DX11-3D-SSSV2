#pragma once

#include <vector>
#include "Collision/Collider.h"

/// 衝突システムが現在の有効な地形 Collider から作る、読み取り専用の形状の写し。
/// 地形オブジェクトへのポインターは持たない。高度場の格子データは元の Collider と共有する。
struct StageCollisionData
{
    /// Quad・OBB・円柱・Ramp・高度場。AABB は OBB に変換済み。面の役割は種類ではなく法線で決める。
    std::vector<Collider> Terrain;
};
