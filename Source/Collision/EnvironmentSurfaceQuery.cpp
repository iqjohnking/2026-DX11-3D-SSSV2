#include "Collision/EnvironmentSurfaceQuery.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>

namespace
{
    using EnvironmentSurfaceQuery::SurfaceHit;

    // 1/√2。斜め方向の点（axisX ± axisZ）を、軸方向の点と同じ半径の円周上に置くための係数。
    constexpr float kDiagonalRadiusScale = 0.70710678f;
    // lhs→rhs の辺に対して value がどちら側にあるか（XZ 平面の外積）。
    float CrossXZ(const Vector3& lhs, const Vector3& rhs, const Vector3& value)
    {
        return (rhs.x - lhs.x) * (value.z - lhs.z) - (rhs.z - lhs.z) * (value.x - lhs.x);
    }

    bool IsPointInsideTriangleXZ(const Vector3& point, const Vector3& a, const Vector3& b, const Vector3& c)
    {
        const float c0 = CrossXZ(a, b, point);
        const float c1 = CrossXZ(b, c, point);
        const float c2 = CrossXZ(c, a, point);
        return (c0 >= -1.0e-4f && c1 >= -1.0e-4f && c2 >= -1.0e-4f) || (c0 <= 1.0e-4f && c1 <= 1.0e-4f && c2 <= 1.0e-4f);
    }

    std::array<CollisionPlane, 6> BuildBoxPlanes(const BoundingBoxOBB& box)
    {
        const Vector3 halfX = box.AxisX * (box.LengthX * 0.5f);
        const Vector3 halfY = box.AxisY * (box.LengthY * 0.5f);
        const Vector3 halfZ = box.AxisZ * (box.LengthZ * 0.5f);
        return {{
            {box.WorldCenter + halfX, box.AxisX}, {box.WorldCenter - halfX, -box.AxisX},
            {box.WorldCenter + halfY, box.AxisY}, {box.WorldCenter - halfY, -box.AxisY},
            {box.WorldCenter + halfZ, box.AxisZ}, {box.WorldCenter - halfZ, -box.AxisZ}
        }};
    }

    // X/Z を固定した鉛直線を各面で切り、凸形状の中にある区間の上端の高さとその面の法線を得る。
    bool FindUpperSurface(const std::array<CollisionPlane, 6>& planes, const Vector3& position, SurfaceHit& outHit)
    {
        float minY = -std::numeric_limits<float>::infinity();
        float maxY = std::numeric_limits<float>::infinity();
        Vector3 normal = Vector3::Up;
        for (const CollisionPlane& plane : planes)
        {
            const float horizontalDistance = plane.Normal.x * (position.x - plane.Point.x) +
                plane.Normal.z * (position.z - plane.Point.z);
            if (std::abs(plane.Normal.y) <= 1.0e-6f)
            {
                if (horizontalDistance > 1.0e-5f)
                {
                    return false;
                }
                continue;
            }

            const float y = plane.Point.y - horizontalDistance / plane.Normal.y;
            if (plane.Normal.y < 0.0f)
            {
                minY = std::max(minY, y);
            }
            else if (y < maxY)
            {
                maxY = y;
                normal = plane.Normal;
            }
        }
        if (minY > maxY + 1.0e-5f || !std::isfinite(maxY))
        {
            return false;
        }
        outHit = {{position.x, maxY, position.z}, normal, maxY};
        return true;
    }

    bool CastDownShape(const BoundingBoxOBB& box, const Vector3& position, SurfaceHit& outHit)
    {
        return FindUpperSurface(BuildBoxPlanes(box), position, outHit);
    }

    bool CastDownShape(const BoundingCylinder& cylinder, const Vector3& position, SurfaceHit& outHit)
    {
        const float deltaX = position.x - cylinder.Center.x;
        const float deltaZ = position.z - cylinder.Center.z;
        if (deltaX * deltaX + deltaZ * deltaZ > cylinder.Radius * cylinder.Radius)
        {
            return false;
        }
        const float capY = cylinder.Center.y + cylinder.Height * 0.5f;
        outHit = {{position.x, capY, position.z}, Vector3::Up, capY};
        return true;
    }

    bool CastDownShape(const RampCollider& ramp, const Vector3& position, SurfaceHit& outHit)
    {
        return FindUpperSurface(ramp.Planes, position, outHit);
    }

    bool CastDownShape(const QuadCollider& surface, const Vector3& position, SurfaceHit& outHit)
    {
        Vector3 normal = (surface.Corners[1] - surface.Corners[0]).Cross(surface.Corners[3] - surface.Corners[0]);
        if (normal.LengthSquared() <= 1.0e-6f)
        {
            return false;
        }
        normal.Normalize();
        if (normal.y <= 1.0e-6f ||
            (!IsPointInsideTriangleXZ(position, surface.Corners[0], surface.Corners[1], surface.Corners[2]) &&
             !IsPointInsideTriangleXZ(position, surface.Corners[0], surface.Corners[2], surface.Corners[3])))
        {
            return false;
        }
        const float surfaceY = surface.Corners[0].y -
            (normal.x * (position.x - surface.Corners[0].x) + normal.z * (position.z - surface.Corners[0].z)) / normal.y;
        outHit = {{position.x, surfaceY, position.z}, normal, surfaceY};
        return true;
    }

    bool CastDownShape(const HeightfieldCollider& field, const Vector3& position, SurfaceHit& outHit)
    {
        float height = 0.0f;
        Vector3 normal = Vector3::Up;
        if (!FindHeightfieldSurface(field, position, height, normal))
        {
            return false;
        }
        outHit = {{position.x, height, position.z}, normal, height};
        return true;
    }

    struct BoundsXZ
    {
        float MinX = -std::numeric_limits<float>::infinity();
        float MaxX = std::numeric_limits<float>::infinity();
        float MinZ = -std::numeric_limits<float>::infinity();
        float MaxZ = std::numeric_limits<float>::infinity();
        bool Overlaps(const BoundsXZ& other) const
        {
            return MinX <= other.MaxX && other.MinX <= MaxX && MinZ <= other.MaxZ && other.MinZ <= MaxZ;
        }
    };
    BoundsXZ GetBoundsXZ(const BoundingBoxOBB& box)
    {
        const float extentX = (std::abs(box.AxisX.x) * box.LengthX + std::abs(box.AxisY.x) * box.LengthY +
            std::abs(box.AxisZ.x) * box.LengthZ) * 0.5f;
        const float extentZ = (std::abs(box.AxisX.z) * box.LengthX + std::abs(box.AxisY.z) * box.LengthY +
            std::abs(box.AxisZ.z) * box.LengthZ) * 0.5f;
        return {box.WorldCenter.x - extentX, box.WorldCenter.x + extentX, box.WorldCenter.z - extentZ, box.WorldCenter.z + extentZ};
    }
    BoundsXZ GetBoundsXZ(const BoundingCylinder& cylinder)
    {
        return {cylinder.Center.x - cylinder.Radius, cylinder.Center.x + cylinder.Radius,
            cylinder.Center.z - cylinder.Radius, cylinder.Center.z + cylinder.Radius};
    }
    BoundsXZ GetBoundsXZ(const RampCollider& ramp) { return GetBoundsXZ(ramp.BroadPhaseBounds); }
    BoundsXZ GetBoundsXZ(const QuadCollider& surface)
    {
        BoundsXZ bounds{surface.Corners[0].x, surface.Corners[0].x, surface.Corners[0].z, surface.Corners[0].z};
        for (const Vector3& corner : surface.Corners)
        {
            bounds = {std::min(bounds.MinX, corner.x), std::max(bounds.MaxX, corner.x),
                std::min(bounds.MinZ, corner.z), std::max(bounds.MaxZ, corner.z)};
        }
        return bounds;
    }
    BoundsXZ GetBoundsXZ(const HeightfieldCollider& field)
    {
        if (!field.Grid) return {};

        // 高さの問い合わせは端に許容差を持つので、隣の地面との継ぎ目を落とさないよう少し広げる。
        constexpr float kMargin = 0.01f;
        const float halfX = field.Grid->Width * 0.5f;
        const float halfZ = field.Grid->Depth * 0.5f;
        const float extentX = std::abs(field.World._11) * halfX + std::abs(field.World._31) * halfZ + kMargin;
        const float extentZ = std::abs(field.World._13) * halfX + std::abs(field.World._33) * halfZ + kMargin;
        return {field.World._41 - extentX, field.World._41 + extentX, field.World._43 - extentZ, field.World._43 + extentZ};
    }

    template <typename Visit>
    void VisitTerrainShape(const Collider& collider, Visit&& visit)
    {
        switch (collider.shape)
        {
        case ColliderShape::Quad: visit(collider.quad); break;
        case ColliderShape::OBB: visit(collider.obb); break;
        case ColliderShape::Cylinder: visit(collider.cylinder); break;
        case ColliderShape::Ramp: visit(collider.ramp); break;
        case ColliderShape::Heightfield: visit(collider.heightfield); break;
        default: break;
        }
    }
}

namespace EnvironmentSurfaceQuery
{
    // ===== 地面の問い合わせ =====

    SamplePoints BuildSamplePoints(
        const Vector3& center,
        const Vector3& axisX,
        const Vector3& axisZ,
        float radius)
    {
        SamplePoints points{};
        points[0] = center;
        points[1] = center + axisX * radius;
        points[2] = center - axisX * radius;
        points[3] = center + axisZ * radius;
        points[4] = center - axisZ * radius;
        points[5] = center + (axisX + axisZ) * (radius * kDiagonalRadiusScale);
        points[6] = center + (axisX - axisZ) * (radius * kDiagonalRadiusScale);
        points[7] = center + (-axisX + axisZ) * (radius * kDiagonalRadiusScale);
        points[8] = center - (axisX + axisZ) * (radius * kDiagonalRadiusScale);
        return points;
    }

    bool CastDown(const Collider& collider, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit)
    {
        bool isHit = false;
        VisitTerrainShape(collider, [&](const auto& shape)
        {
            SurfaceHit hit{};
            if (CastDownShape(shape, position, hit) && hit.Height <= topY && hit.Height >= bottomY)
            {
                outHit = hit;
                isHit = true;
            }
        });
        return isHit;
    }

    void VisitDownSampleHits(const StageCollisionData& collision, std::span<const Vector3> points, float topY, float bottomY,
        const std::function<void(const Collider&, const ShapeHits&)>& visit)
    {
        assert(!points.empty() && points.size() <= kSampleCount);
        BoundsXZ pointBounds{points[0].x, points[0].x, points[0].z, points[0].z};
        for (const Vector3& point : points)
        {
            pointBounds = {std::min(pointBounds.MinX, point.x), std::max(pointBounds.MaxX, point.x),
                std::min(pointBounds.MinZ, point.z), std::max(pointBounds.MaxZ, point.z)};
        }
        // shortcut: 渡された全形状の X/Z 範囲を毎回調べる。移動は NearbyTerrain で絞った地形を渡す。
        // NearbyTerrain の収集は全形状を走査するので、形状が数千になって重くなったら空間分割を入れる。
        for (const Collider& collider : collision.Terrain)
        {
            VisitTerrainShape(collider, [&](const auto& shape)
            {
                if (!GetBoundsXZ(shape).Overlaps(pointBounds)) return;

                ShapeHits hits{};
                bool hasHitInRange = false;
                for (std::size_t index = 0; index < points.size(); ++index)
                {
                    SurfaceHit hit{};
                    if (!CastDownShape(shape, points[index], hit)) continue;

                    if (index == 0)
                    {
                        hits.HasSurfaceAtFirstPoint = std::isfinite(hit.Height);
                    }
                    if (hit.Height <= topY && hit.Height >= bottomY)
                    {
                        hits.InRange[index] = hit;
                        hasHitInRange = true;
                    }
                }
                if (hasHitInRange)
                {
                    visit(collider, hits);
                }
            });
        }
    }

    SampleHits CastDownSamples(const StageCollisionData& collision, std::span<const Vector3> points, float topY, float bottomY)
    {
        SampleHits hits{};
        VisitDownSampleHits(collision, points, topY, bottomY, [&](const Collider& collider, const ShapeHits& shapeHits)
        {
            for (std::size_t index = 0; index < points.size(); ++index)
            {
                const std::optional<SurfaceHit>& hit = shapeHits.InRange[index];
                if (hit && (!hits[index] || hit->Height > hits[index]->Hit.Height))
                {
                    hits[index] = SampleHit{*hit, &collider};
                }
            }
        });
        return hits;
    }

    bool CastDown(const StageCollisionData& collision, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit)
    {
        const SampleHits hits = CastDownSamples(collision, {&position, 1}, topY, bottomY);
        if (!hits[0]) return false;

        outHit = hits[0]->Hit;
        return true;
    }

    // ===== 周囲の地形 =====

    const StageCollisionData& NearbyTerrain::Get(const StageCollisionData& stage, const Vector3& center, float radius)
    {
        const float offset = std::max(std::abs(center.x - m_Center.x), std::abs(center.z - m_Center.z));
        if (m_Terrain.Revision == stage.Revision && offset + radius <= m_Radius) return m_Terrain;

        // 必要な範囲より広く集め、少し動いただけでは集め直さない。
        constexpr float kExtraRadius = 2.0f;
        m_Center = center;
        m_Radius = radius + kExtraRadius;
        m_Terrain.Revision = stage.Revision;
        m_Terrain.Terrain.clear();
        const BoundsXZ range{center.x - m_Radius, center.x + m_Radius, center.z - m_Radius, center.z + m_Radius};
        for (const Collider& collider : stage.Terrain)
        {
            VisitTerrainShape(collider, [&](const auto& shape)
            {
                if (GetBoundsXZ(shape).Overlaps(range))
                {
                    m_Terrain.Terrain.push_back(collider);
                }
            });
        }
        return m_Terrain;
    }

    // ===== 検証 =====

    void DebugVerifyCastDown(const StageCollisionData& collision)
    {
        // 既存の線分判定と、各形状の数点で入口の高さが一致するかを見る。
        // 線は形状の上下の範囲より 1 外から引く（中から始めると線分判定は即座に当たりを返す）。
        const auto check = [](const Collider& collider, const Vector3& point, float halfHeight)
        {
            const float topY = point.y + halfHeight + 1.0f;
            const float bottomY = point.y - halfHeight - 1.0f;
            SurfaceHit hit{};
            const bool isCastHit = CastDown(collider, point, topY, bottomY, hit);
            float hitT = 0.0f;
            const Segment segment{{point.x, topY, point.z}, {point.x, bottomY, point.z}};
            const bool isSegmentHit = IntersectSegment(segment, collider, hitT);
            assert(isCastHit == isSegmentHit);
            assert(!isCastHit || std::abs(hit.Height - (topY - (topY - bottomY) * hitT)) <= 1.0e-3f);
            (void)isCastHit;
            (void)isSegmentHit;
        };
        const auto checkBox = [&](const Collider& collider, const BoundingBoxOBB& bounds)
        {
            const float halfHeight = (std::abs(bounds.AxisX.y) * bounds.LengthX + std::abs(bounds.AxisY.y) * bounds.LengthY +
                std::abs(bounds.AxisZ.y) * bounds.LengthZ) * 0.5f;
            // 傾いた箱では軸方向にずらすと高さも変わる。線が箱の中から始まらないよう、高さは中心のまま X/Z だけずらす。
            const auto checkAt = [&](const Vector3& offset)
            {
                check(collider, {bounds.WorldCenter.x + offset.x, bounds.WorldCenter.y, bounds.WorldCenter.z + offset.z}, halfHeight);
            };
            checkAt(Vector3::Zero);
            for (const float sign : {-0.25f, 0.25f})
            {
                checkAt(bounds.AxisX * (bounds.LengthX * sign));
                checkAt(bounds.AxisZ * (bounds.LengthZ * sign));
            }
        };
        for (const Collider& collider : collision.Terrain)
        {
            switch (collider.shape)
            {
            case ColliderShape::OBB: checkBox(collider, collider.obb); break;
            case ColliderShape::Ramp: checkBox(collider, collider.ramp.BroadPhaseBounds); break;
            case ColliderShape::Cylinder:
                check(collider, collider.cylinder.Center, collider.cylinder.Height * 0.5f);
                check(collider, collider.cylinder.Center + Vector3(collider.cylinder.Radius * 0.5f, 0.0f, 0.0f),
                    collider.cylinder.Height * 0.5f);
                break;
            default: break;
            }
        }
    }
}
