#pragma once

#include <vector>
#include <DirectXCollision.h>
#include "Collision/Collider.h"

/// 一フレームの衝突表示に使う線の両端と色。
struct CollisionDebugLine
{
    Vector3 Start;
    Vector3 End;
};

/// Gizmo 用の形状生成と画面への投影。衝突データや GPU 状態は変更しない。
class CollisionDebugDrawer final
{
public:
    static std::vector<CollisionDebugLine> BuildLines(
        const Collider& collider, const DirectX::BoundingFrustum& viewFrustum, const Matrix& view);
    static std::vector<CollisionDebugLine> BuildLines(const BoundingBoxAABB& bounds);
    static std::vector<CollisionDebugLine> BuildLines(const BoundingBoxOBB& bounds);
    static bool ProjectLine(
        const CollisionDebugLine& line,
        const Matrix& viewProjection,
        float width,
        float height,
        DirectX::SimpleMath::Vector2& start,
        DirectX::SimpleMath::Vector2& end);
};
