#include "Object/Terrain/StageBoundaryWall.h"

#include "Scene/Definition/SceneDefinition.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 高速の衝刺でも一フレームで抜けない厚み。
    constexpr float kThickness = 10.0f;
    // 跳躍や空中衝刺で越えられない高さ。地形の起伏（最大 14）より十分に下から始める。
    constexpr float kBottomY = -100.0f;
    constexpr float kTopY = 300.0f;
}

StageBoundaryWall::StageBoundaryWall(const StageBoundarySettings& boundary)
{
    const float height = kTopY - kBottomY;
    const float centerY = (kTopY + kBottomY) * 0.5f;
    const Vector2 center = (boundary.Min + boundary.Max) * 0.5f;
    const Vector2 size = boundary.Max - boundary.Min;
    const float half = kThickness * 0.5f;
    // X 方向の壁は角まで延ばし、四隅に隙間を作らない。
    const auto addWall = [&](const Vector3& wallCenter, float width, float depth)
    {
        Collider wall;
        wall.kind = ColliderKind::Stage;
        wall.type = ColliderType::OBB;
        wall.obb = SetOBB(Vector3::Zero, wallCenter, width, height, depth);
        AddCollider(std::move(wall));
    };
    addWall({boundary.Min.x - half, centerY, center.y}, kThickness, size.y + kThickness * 2.0f);
    addWall({boundary.Max.x + half, centerY, center.y}, kThickness, size.y + kThickness * 2.0f);
    addWall({center.x, centerY, boundary.Min.y - half}, size.x, kThickness);
    addWall({center.x, centerY, boundary.Max.y + half}, size.x, kThickness);
}
