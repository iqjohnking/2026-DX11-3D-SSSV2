#pragma once

#include <vector>
#include "Collision/Collider.h"

// 衝突システムが現在の有効な地形 Collider から作る、読み取り専用の形状の写し。
// 実行中の状態・所有権・オブジェクトポインターは保持しない。
struct StageCollisionData
{
    std::vector<QuadCollider> WalkableSurfaces;
    std::vector<Collider> Platforms;
    std::vector<RampCollider> Ramps;
    std::vector<HeightfieldCollider> Heightfields;
};
