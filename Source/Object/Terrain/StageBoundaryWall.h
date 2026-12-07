#pragma once

#include <array>
#include <SimpleMath.h>
#include "Object/ObjectBase.h"

/// ステージの範囲の四辺に置く、見えない壁。地形の Collider だけを持ち、描画・影・カメラの避障には関わらない。
class StageBoundaryWall final : public ObjectBase
{
public:
    /// min／max は XZ の範囲。Vector2 の y はワールドの Z。
    StageBoundaryWall(const DirectX::SimpleMath::Vector2& min, const DirectX::SimpleMath::Vector2& max);

private:
    void OnTransformApplied() override;
    struct Wall
    {
        Vector3 Center;
        Vector3 Size;
        ColliderId Id = 0;
    };
    std::array<Wall, 4> m_Walls;
};
