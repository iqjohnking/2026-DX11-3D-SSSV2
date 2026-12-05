#include "Tools/Debug/Gizmos/CollisionDebugDrawer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#include "Math/MathUtil.h"

namespace
{
    // 円周を近似する線分数。増やすほど滑らかになる。
    constexpr int kCircleSegments = 24;

    // カプセル端部の四分円を近似する分割数。
    constexpr int kCapSegments = 6;

    // 長さの退化や透視除算のゼロ付近を判定するしきい値。
    constexpr float kEpsilon = 1.0e-6f;

    // 両端が有効な線分だけをワールド座標の描画リストへ追加する。
    void AddLine(std::vector<CollisionDebugLine>& lines, const Vector3& start, const Vector3& end)
    {
        if (MathUtil::IsFinite(start) && MathUtil::IsFinite(end))
        {
            lines.push_back({start, end});
        }
    }

    // 中心と平面内の二軸から円周を作り、短い線分として追加する。
    void AddRing(
        std::vector<CollisionDebugLine>& lines,
        const Vector3& center,
        const Vector3& axisX,
        const Vector3& axisY,
        float radius)
    {
        if (!std::isfinite(radius) || radius <= 0.0f) return;

        for (int i = 0; i < kCircleSegments; ++i)
        {
            const float a = DirectX::XM_2PI * static_cast<float>(i) / kCircleSegments;
            const float b = DirectX::XM_2PI * static_cast<float>(i + 1) / kCircleSegments;
            AddLine(
                lines,
                center + radius * (axisX * std::cos(a) + axisY * std::sin(a)),
                center + radius * (axisX * std::cos(b) + axisY * std::sin(b)));
        }
    }

    // 互いに直交する三つの円で球の輪郭を表す。
    void AddSphere(std::vector<CollisionDebugLine>& lines, const Vector3& center, float radius)
    {
        AddRing(lines, center, Vector3::UnitX, Vector3::UnitY, radius);
        AddRing(lines, center, Vector3::UnitY, Vector3::UnitZ, radius);
        AddRing(lines, center, Vector3::UnitZ, Vector3::UnitX, radius);
    }

    // 中心と三方向の半辺ベクトルから八頂点と十二辺を作る。AABB と OBB で共用する。
    void AddBox(
        std::vector<CollisionDebugLine>& lines,
        const Vector3& center,
        const Vector3& halfX,
        const Vector3& halfY,
        const Vector3& halfZ)
    {
        std::array<Vector3, 8> corners;
        // 頂点番号の各ビットを使い、半辺の正負と隣接頂点を決める。辺は重複追加しない。
        for (unsigned int i = 0; i < corners.size(); ++i)
        {
            corners[i] = center + ((i & 1) ? halfX : -halfX) +
                                  ((i & 2) ? halfY : -halfY) + ((i & 4) ? halfZ : -halfZ);
        }
        // 頂点番号の各ビットを使い、半辺の正負と隣接頂点を決める。辺は重複追加しない。
        for (unsigned int i = 0; i < corners.size(); ++i)
        {
            for (unsigned int axis : {1u, 2u, 4u})
            {
                if (i < (i ^ axis))
                {
                    AddLine(lines, corners[i], corners[i ^ axis]);
                }
            }
        }
    }

    // 法線に垂直な二本の単位軸を作る。平行になりにくい基準軸を選ぶ。
    void GetPlaneAxes(Vector3 normal, Vector3& axisX, Vector3& axisY)
    {
        normal.Normalize();
        const Vector3 reference = (std::abs(normal.y) < 0.9f) ? Vector3::UnitY : Vector3::UnitX;
        axisX = normal.Cross(reference);
        axisX.Normalize();
        axisY = normal.Cross(axisX);
    }

    // 中心線の両端に円と半球の輪郭を作り、側面の四本の線で結ぶ。
    void AddCapsule(std::vector<CollisionDebugLine>& lines, const BoundingCapsule& capsule)
    {
        if (!MathUtil::IsFinite(capsule.StartPoint) || !MathUtil::IsFinite(capsule.EndPoint) ||
            !std::isfinite(capsule.Radius) || capsule.Radius <= 0.0f) return;
        Vector3 axis = capsule.EndPoint - capsule.StartPoint;
        // 中心線がほぼゼロなら球として表示し、方向の正規化を避ける。
        if (axis.LengthSquared() < kEpsilon)
        {
            AddSphere(lines, capsule.StartPoint, capsule.Radius);
            return;
        }
        axis.Normalize();
        Vector3 sideX, sideY;
        GetPlaneAxes(axis, sideX, sideY);
        AddRing(lines, capsule.StartPoint, sideX, sideY, capsule.Radius);
        AddRing(lines, capsule.EndPoint, sideX, sideY, capsule.Radius);
        for (int side = 0; side < 4; ++side)
        {
            const float angle = DirectX::XM_PIDIV2 * static_cast<float>(side);
            const Vector3 radial = sideX * std::cos(angle) + sideY * std::sin(angle);
            AddLine(
                lines,
                capsule.StartPoint + radial * capsule.Radius,
                capsule.EndPoint + radial * capsule.Radius);
            // 各側面方向について、両端から外向きに半球の弧を追加する。
            for (int part = 0; part < kCapSegments; ++part)
            {
                const float a = DirectX::XM_PIDIV2 * static_cast<float>(part) / kCapSegments;
                const float b = DirectX::XM_PIDIV2 * static_cast<float>(part + 1) / kCapSegments;
                for (int end = 0; end < 2; ++end)
                {
                    const Vector3 center = end ? capsule.EndPoint : capsule.StartPoint;
                    const Vector3 outward = end ? axis : -axis;
                    AddLine(
                        lines,
                        center + capsule.Radius * (radial * std::cos(a) + outward * std::sin(a)),
                        center + capsule.Radius * (radial * std::cos(b) + outward * std::sin(b)));
                }
            }
        }
    }

    // 線の数を抑えるため、外周と 8 マスごとの格子線だけを面に沿って描く。
    void AddHeightfield(std::vector<CollisionDebugLine>& lines, const HeightfieldCollider& heightfield,
        const DirectX::BoundingFrustum& viewFrustum, const Matrix& view)
    {
        if (!heightfield.Grid) return;

        const HeightfieldGrid& grid = *heightfield.Grid;
        const Matrix& world = heightfield.World;
        const Matrix worldView = world * view;
        constexpr int kLineInterval = 8;
        constexpr int kChunkCells = 32;
        const int lastX = grid.CountX - 1;
        const int lastZ = grid.CountZ - 1;
        for (int firstZ = 0; firstZ < lastZ; firstZ += kChunkCells)
        {
            const int endZ = firstZ + std::min(kChunkCells, lastZ - firstZ);
            for (int firstX = 0; firstX < lastX; firstX += kChunkCells)
            {
                const int endX = firstX + std::min(kChunkCells, lastX - firstX);
                const Vector3 first = grid.GetPoint(firstX, firstZ);
                const Vector3 end = grid.GetPoint(endX, endZ);
                const Vector3 min(first.x, 0.0f, first.z);
                const Vector3 max(end.x, grid.HeightLimit, end.z);
                const DirectX::BoundingBox localBounds((min + max) * 0.5f, (max - min) * 0.5f);
                DirectX::BoundingBox viewBounds;
                localBounds.Transform(viewBounds, worldView);
                // 視錐台の外にある区画は、線分を作る前に除く。
                if (!viewFrustum.Intersects(viewBounds))
                {
                    continue;
                }

                // 区画の境界線は片側だけで作り、地形の外周も残す。
                const int zLineEnd = endZ + (endZ == lastZ);
                for (int z = firstZ; z < zLineEnd; ++z)
                {
                    if (z % kLineInterval != 0 && z != lastZ) continue;
                    for (int x = firstX; x < endX; ++x)
                    {
                        AddLine(lines, Vector3::Transform(grid.GetPoint(x, z), world), Vector3::Transform(grid.GetPoint(x + 1, z), world));
                    }
                }
                const int xLineEnd = endX + (endX == lastX);
                for (int x = firstX; x < xLineEnd; ++x)
                {
                    if (x % kLineInterval != 0 && x != lastX) continue;
                    for (int z = firstZ; z < endZ; ++z)
                    {
                        AddLine(lines, Vector3::Transform(grid.GetPoint(x, z), world), Vector3::Transform(grid.GetPoint(x, z + 1), world));
                    }
                }
            }
        }
    }
}

//////////////////////
// namespace is over /
//////////////////////

// 有効な Collider を形状別のワールド座標線分へ変換する。衝突データ自体は変更しない。
std::vector<CollisionDebugLine> CollisionDebugDrawer::BuildLines(
    const Collider& collider, const DirectX::BoundingFrustum& viewFrustum, const Matrix& view)
{
    std::vector<CollisionDebugLine> lines;
    if (!collider.IsEnabled) return lines;

    switch (collider.type)
    {
    // 形状なしの場合は線を生成しない。
    case ColliderType::None: break;
    // 線分は始点と終点をそのまま結ぶ。
    case ColliderType::Segment:
        AddLine(lines, collider.segment.StartPoint, collider.segment.EndPoint);
        break;
    case ColliderType::Plane:
    {
        // 無限平面の表示だけ有限サイズに切り取る。衝突範囲は変更しない。
        const CollisionPlane& plane = collider.plane;
        if (!MathUtil::IsFinite(plane.Normal) || plane.Normal.LengthSquared() < kEpsilon ||
            !std::isfinite(collider.planeSize) || collider.planeSize <= 0.0f)
        {
            break;
        }
        Vector3 x, y;
        GetPlaneAxes(plane.Normal, x, y);
        x *= collider.planeSize * 0.5f;
        y *= collider.planeSize * 0.5f;
        const std::array<Vector3, 4> corners{plane.Point - x - y, plane.Point + x - y,
                                            plane.Point + x + y, plane.Point - x + y};
        for (std::size_t i = 0; i < corners.size(); ++i)
        {
            AddLine(lines, corners[i], corners[(i + 1) % corners.size()]);
        }
        break;
    }
    // 球は三方向の円で表示する。
    case ColliderType::Sphere:
        AddSphere(lines, collider.sphere.Center, collider.sphere.Radius);
        break;
    // カプセルは中心線の向きに合わせた側面と丸い端部で表示する。
    case ColliderType::Capsule:
        AddCapsule(lines, collider.capsule);
        break;
    // 直立円柱は上下の円と四方向の側面線で表示する。
    case ColliderType::Cylinder:
    {
        const BoundingCylinder& cylinder = collider.cylinder;
        if (!std::isfinite(cylinder.Height) || cylinder.Height <= 0.0f ||
            !std::isfinite(cylinder.Radius) || cylinder.Radius <= 0.0f)
        {
            break;
        }
        const Vector3 top = cylinder.Center + Vector3::UnitY * cylinder.Height * 0.5f;
        const Vector3 bottom = cylinder.Center - Vector3::UnitY * cylinder.Height * 0.5f;
        AddRing(lines, top, Vector3::UnitX, Vector3::UnitZ, cylinder.Radius);
        AddRing(lines, bottom, Vector3::UnitX, Vector3::UnitZ, cylinder.Radius);
        for (const DirectX::SimpleMath::Vector3& direction : {Vector3::UnitX, -Vector3::UnitX, Vector3::UnitZ, -Vector3::UnitZ})
        {
            AddLine(lines, top + direction * cylinder.Radius, bottom + direction * cylinder.Radius);
        }
        break;
    }
    // 軸平行ボックスは最小・最大座標から中心と各半辺を求める。
    case ColliderType::AABB:
    {
        const Vector3 size = collider.aabb.Max - collider.aabb.Min;
        if (size.x <= 0.0f || size.y <= 0.0f || size.z <= 0.0f)
        {
            break;
        }
        AddBox(
            lines,
            (collider.aabb.Min + collider.aabb.Max) * 0.5f,
            Vector3::UnitX * size.x * 0.5f,
            Vector3::UnitY * size.y * 0.5f,
            Vector3::UnitZ * size.z * 0.5f);
        break;
    }
    // 有向ボックスは保存済みの中心・ローカル軸・辺長を使って表示する。
    case ColliderType::OBB:
    {
        const BoundingBoxOBB& box = collider.obb;
        if (box.LengthX <= 0.0f || box.LengthY <= 0.0f || box.LengthZ <= 0.0f)
        {
            break;
        }
        AddBox(
            lines,
            box.WorldCenter,
            box.AxisX * box.LengthX * 0.5f,
            box.AxisY * box.LengthY * 0.5f,
            box.AxisZ * box.LengthZ * 0.5f);
        break;
    }
    // Ramp の八頂点を既定の十二辺で結ぶ。重なる辺や退化した辺も定義どおりに扱う。
    case ColliderType::Ramp:
    {
        constexpr std::size_t edges[12][2] = {
            {0,1}, {1,2}, {2,3}, {3,0}, {4,5}, {5,6}, {6,7}, {7,4}, {0,4}, {1,5}, {2,6}, {3,7}};
        for (const std::size_t (&edge)[2] : edges)
        {
            AddLine(lines, collider.ramp.Vertices[edge[0]], collider.ramp.Vertices[edge[1]]);
        }
        break;
    }
    // 四角形の四隅を順番に結び、最後の頂点から最初へ閉じる。
    case ColliderType::Quad:
        for (std::size_t i = 0; i < collider.quad.Corners.size(); ++i)
        {
            AddLine(lines, collider.quad.Corners[i], collider.quad.Corners[(i + 1) % 4]);
        }
        break;
    case ColliderType::Heightfield:
        AddHeightfield(lines, collider.heightfield, viewFrustum, view);
        break;
    }
    return lines;
}

// ワールド線分を視錐台で切り取り、画面内の二次元座標へ変換する。表示できない場合は false。
bool CollisionDebugDrawer::ProjectLine(
    const CollisionDebugLine& line,
    const Matrix& viewProjection,
    float width,
    float height,
    DirectX::SimpleMath::Vector2& start,
    DirectX::SimpleMath::Vector2& end)
{
    using DirectX::SimpleMath::Vector4;
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0f || height <= 0.0f) return false;

    // 両端を同次クリップ座標へ変換する。w による除算は切り取りの後で行う。
    Vector4 a = Vector4::Transform(Vector4(line.Start.x, line.Start.y, line.Start.z, 1.0f), viewProjection);
    Vector4 b = Vector4::Transform(Vector4(line.End.x, line.End.y, line.End.z, 1.0f), viewProjection);
    if (!MathUtil::IsFinite(a) || !MathUtil::IsFinite(b)) return false;

    // 除算前に視錐台の六面で切り取り、背後や近距離の線が画面全体へ飛ぶのを防ぐ。
    float enter = 0.0f, leave = 1.0f;
    // 左・右・下・上・近・遠の各境界に対する内側距離。DirectX の奥行き範囲は 0～w。
    const std::array<float, 6> distanceA{a.x+a.w, a.w-a.x, a.y+a.w, a.w-a.y, a.z, a.w-a.z};
    const std::array<float, 6> distanceB{b.x+b.w, b.w-b.x, b.y+b.w, b.w-b.y, b.z, b.w-b.z};
    // 両端が同じ境界の外なら破棄し、境界をまたぐ場合は線分の有効区間を狭める。
    for (std::size_t i = 0; i < distanceA.size(); ++i)
    {
        if (distanceA[i] < 0.0f && distanceB[i] < 0.0f) return false;

        if (distanceA[i] < 0.0f || distanceB[i] < 0.0f)
        {
            const float t = distanceA[i] / (distanceA[i] - distanceB[i]);
            if (distanceA[i] < 0.0f)
            {
                enter = std::max(enter, t);
            }
            else
            {
                leave = std::min(leave, t);
            }
        }
    }
    if (enter > leave) return false;

    // 求めた進入・退出位置で両端を切り詰める。
    const Vector4 delta = b - a;
    b = a + delta * leave;
    a += delta * enter;
    if (a.w <= kEpsilon || b.w <= kEpsilon) return false;

    // 透視除算後の座標をピクセルへ変換する。画面の Y 軸は下向きなので符号を反転する。
    start = {(a.x/a.w + 1.0f) * width * 0.5f, (1.0f - a.y/a.w) * height * 0.5f};
    end = {(b.x/b.w + 1.0f) * width * 0.5f, (1.0f - b.y/b.w) * height * 0.5f};
    return true;
}
