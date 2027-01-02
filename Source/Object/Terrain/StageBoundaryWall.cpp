#include "Object/Terrain/StageBoundaryWall.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 高速のダッシュでも一フレームで抜けない厚み。
    constexpr float kThickness = 10.0f;
    // 跳躍や空中ダッシュで越えられない高さ。地形の起伏（最大 14）より十分に下から始める。
    constexpr float kBottomY = -100.0f;
    constexpr float kTopY = 300.0f;
}

StageBoundaryWall::StageBoundaryWall(const Vector2& min, const Vector2& max)
{
    const float height = kTopY - kBottomY;
    const float centerY = (kTopY + kBottomY) * 0.5f;
    const Vector2 center = (min + max) * 0.5f;
    const Vector2 size = max - min;
    const float half = kThickness * 0.5f;
    // X 方向の壁は角まで延ばし、四隅に隙間を作らない。
    const auto addWall = [&](std::size_t index, const Vector3& wallCenter, float width, float depth)
    {
        Collider wall;
        wall.type = ColliderType::Stage;
        wall.shape = ColliderShape::OBB;
        m_Walls[index] = {wallCenter, {width, height, depth}, AddCollider(std::move(wall)).GetId()};
    };
    addWall(0, {min.x - half, centerY, center.y}, kThickness, size.y + kThickness * 2.0f);
    addWall(1, {max.x + half, centerY, center.y}, kThickness, size.y + kThickness * 2.0f);
    addWall(2, {center.x, centerY, min.y - half}, size.x, kThickness);
    addWall(3, {center.x, centerY, max.y + half}, size.x, kThickness);
    OnTransformApplied();
}

void StageBoundaryWall::OnTransformApplied()
{
    const Transform world = GetWorldTransform();
    const Matrix rotation = world.GetRotationMatrix();
    for (const Wall& wall : m_Walls)
    {
        if (Collider* collider = FindCollider(wall.Id))
        {
            const Vector3 center = Vector3::Transform(wall.Center, world.GetMatrix());
            const Vector3 size = wall.Size * world.GetScale();
            collider->obb = SetOBB(rotation, center, size.x, size.y, size.z);
        }
    }
}
