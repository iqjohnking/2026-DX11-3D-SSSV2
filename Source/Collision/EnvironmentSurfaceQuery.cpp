#include "Collision/EnvironmentSurfaceQuery.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <type_traits>

namespace
{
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

    bool IsUpright(const BoundingBoxOBB& box)
    {
        return std::abs(box.AxisY.x) <= 1.0e-6f && std::abs(box.AxisY.z) <= 1.0e-6f && box.AxisY.y > 0.0f;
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
    bool FindUpperSurface(const std::array<CollisionPlane, 6>& planes, const Vector3& position,
        EnvironmentSurfaceQuery::SurfaceType type, EnvironmentSurfaceQuery::SurfaceHit& outHit)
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
        outHit = {{position.x, maxY, position.z}, normal, maxY, type};
        return true;
    }

    bool GetRampLocalPosition(const RampCollider& ramp, const Vector3& worldPosition, float& outX, float& outZ)
    {
        const Vector3 offset = worldPosition - ramp.BasePosition;
        outX = offset.Dot(ramp.BroadPhaseBounds.AxisX);
        outZ = offset.Dot(ramp.BroadPhaseBounds.AxisZ);
        return std::abs(outX) <= ramp.Width * 0.5f && outZ >= -ramp.BottomLength * 0.5f && outZ <= ramp.BottomLength * 0.5f;
    }

    bool FindRampSurfaceInternal(
        const RampCollider& ramp,
        const Vector3& worldPosition,
        EnvironmentSurfaceQuery::SurfaceHit& outHit)
    {
        if (!IsUpright(ramp.BroadPhaseBounds))
        {
            return FindUpperSurface(ramp.Planes, worldPosition, EnvironmentSurfaceQuery::SurfaceType::Ramp, outHit);
        }

        float localX = 0.0f;
        float localZ = 0.0f;
        if (!GetRampLocalPosition(ramp, worldPosition, localX, localZ))
        {
            return false;
        }

        const float bottomStartZ = -ramp.BottomLength * 0.5f;
        const float bottomEndZ = ramp.BottomLength * 0.5f;
        const float topStartZ = bottomStartZ + (ramp.BottomLength - ramp.TopLength) * ramp.TopPosition;
        const float topEndZ = topStartZ + ramp.TopLength;
        Vector3 localNormal = Vector3::Up;
        float surfaceY = ramp.Height;
        if (localZ < topStartZ)
        {
            const float run = topStartZ - bottomStartZ;
            if (run <= 1.0e-6f)
            {
                return false;
            }
            surfaceY = ramp.Height * (localZ - bottomStartZ) / run;
            localNormal = Vector3(0.0f, 1.0f, -ramp.Height / run);
        }
        else if (localZ > topEndZ)
        {
            const float run = bottomEndZ - topEndZ;
            if (run <= 1.0e-6f)
            {
                return false;
            }
            surfaceY = ramp.Height * (bottomEndZ - localZ) / run;
            localNormal = Vector3(0.0f, 1.0f, ramp.Height / run);
        }

        localNormal.Normalize();
        outHit.Position = Vector3(worldPosition.x, ramp.BasePosition.y + surfaceY, worldPosition.z);
        outHit.Height = ramp.BasePosition.y + surfaceY;
        outHit.Normal = ramp.BroadPhaseBounds.AxisY * localNormal.y + ramp.BroadPhaseBounds.AxisZ * localNormal.z;
        outHit.Normal.Normalize();
        outHit.Type = EnvironmentSurfaceQuery::SurfaceType::Ramp;
        return true;
    }
}

namespace EnvironmentSurfaceQuery
{
    bool FindSurface(
        const StageCollisionData& collision,
        const Vector3& worldPosition,
        float minY,
        float maxY,
        SurfaceHit& outHit,
        float minimumNormalY)
    {
        bool isFound = false;
        const auto accept = [&](SurfaceHit hit)
        {
            if (hit.Normal.y < minimumNormalY || hit.Height < minY || hit.Height > maxY ||
                (isFound && hit.Height <= outHit.Height))
            {
                return;
            }
            // 箱・円柱の上面検索は中心を返すため、実際に照会した X/Z に揃える。
            hit.Position.x = worldPosition.x;
            hit.Position.z = worldPosition.z;
            outHit = hit;
            isFound = true;
        };
        SurfaceHit hit{};
        for (const QuadCollider& surface : collision.WalkableSurfaces)
        {
            if (FindTerrainSurface(surface, worldPosition, minY, maxY, hit))
            {
                accept(hit);
            }
        }
        for (const Collider& platform : collision.Platforms)
        {
            if (platform.type == ColliderType::OBB &&
                FindPlatformSupportBySamples(platform.obb, worldPosition, 0.0f, 1, hit))
            {
                accept(hit);
            }
            else if (platform.type == ColliderType::Cylinder &&
                IsCylinderSupported(platform.cylinder, worldPosition, 0.0f, 1) &&
                FindCylinderTopSurface(platform.cylinder, minY, maxY, hit))
            {
                accept(hit);
            }
        }
        for (const RampCollider& ramp : collision.Ramps)
        {
            if (FindRampSurfaceInternal(ramp, worldPosition, hit))
            {
                accept(hit);
            }
        }
        for (const HeightfieldCollider& field : collision.Heightfields)
        {
            if (FindHeightfieldSurface(field, worldPosition, hit.Height, hit.Normal))
            {
                hit.Position = Vector3(worldPosition.x, hit.Height, worldPosition.z);
                hit.Type = SurfaceType::Terrain;
                accept(hit);
            }
        }
        return isFound;
    }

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

    bool FindTerrainSurface(
        const QuadCollider& surface,
        const Vector3& worldPosition,
        float minY,
        float maxY,
        SurfaceHit& outHit)
    {
        const Vector3 point(worldPosition.x, 0.0f, worldPosition.z);
        Vector3 normal = (surface.Corners[1] - surface.Corners[0]).Cross(surface.Corners[3] - surface.Corners[0]);
        if (normal.LengthSquared() <= 1.0e-6f)
        {
            return false;
        }
        normal.Normalize();
        if (normal.y <= 1.0e-6f ||
            (!IsPointInsideTriangleXZ(point, surface.Corners[0], surface.Corners[1], surface.Corners[2]) &&
             !IsPointInsideTriangleXZ(point, surface.Corners[0], surface.Corners[2], surface.Corners[3])))
        {
            return false;
        }

        const float surfaceY =
            surface.Corners[0].y -
            (normal.x * (point.x - surface.Corners[0].x) + normal.z * (point.z - surface.Corners[0].z)) / normal.y;
        if (surfaceY < minY || surfaceY > maxY)
        {
            return false;
        }

        outHit.Position = Vector3(worldPosition.x, surfaceY, worldPosition.z);
        outHit.Height = surfaceY;
        outHit.Normal = normal;
        outHit.Type = SurfaceType::Terrain;
        return true;
    }

    bool FindPlatformSupportBySamples(const BoundingBoxOBB& box, const Vector3& position, float sampleRadius,
        int minimumSamples, SurfaceHit& outHit, std::span<const RampCollider> coveringRamps)
    {
        const bool isUpright = IsUpright(box);
        const Vector3& axisX = isUpright ? box.AxisX : Vector3::Right;
        const Vector3& axisZ = isUpright ? box.AxisZ : Vector3::Backward;
        const SamplePoints points = BuildSamplePoints(position, axisX, axisZ, sampleRadius);
        std::array<CollisionPlane, 6> planes{};
        if (!isUpright)
        {
            planes = BuildBoxPlanes(box);
        }

        int supportSamples = 0;
        for (const Vector3& point : points)
        {
            SurfaceHit hit{};
            if (isUpright)
            {
                const Vector3 offset = point - box.WorldCenter;
                if (std::abs(offset.Dot(box.AxisX)) > box.LengthX * 0.5f ||
                    std::abs(offset.Dot(box.AxisZ)) > box.LengthZ * 0.5f)
                {
                    continue;
                }
                const float topY = box.WorldCenter.y + box.LengthY * 0.5f;
                hit = {{point.x, topY, point.z}, Vector3::Up, topY, SurfaceType::Platform};
            }
            else if (!FindUpperSurface(planes, point, SurfaceType::Platform, hit))
            {
                continue;
            }
            const bool isCovered = std::any_of(coveringRamps.begin(), coveringRamps.end(), [&](const RampCollider& ramp)
            {
                SurfaceHit rampHit{};
                return FindRampSurfaceInternal(ramp, point, rampHit) && rampHit.Height > hit.Height + 1.0e-3f;
            });
            if (isCovered)
            {
                continue;
            }

            if (supportSamples == 0)
            {
                outHit = hit;
            }
            if (++supportSamples >= minimumSamples)
            {
                return true;
            }
        }
        return false;
    }

    bool IsCylinderSupported(
        const BoundingCylinder& cylinder,
        const Vector3& position,
        float sampleRadius,
        int minimumSamples)
    {
        const SamplePoints points =
            BuildSamplePoints(position, Vector3(1.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, 1.0f), sampleRadius);

        int supportSamples = 0;
        for (const Vector3& point : points)
        {
            const float deltaX = point.x - cylinder.Center.x;
            const float deltaZ = point.z - cylinder.Center.z;
            if (deltaX * deltaX + deltaZ * deltaZ <= cylinder.Radius * cylinder.Radius &&
                ++supportSamples >= minimumSamples)
            {
                return true;
            }
        }

        return false;
    }

    bool FindCylinderTopSurface(const BoundingCylinder& cylinder, float minY, float maxY, SurfaceHit& outHit)
    {
        const float topY = cylinder.Center.y + cylinder.Height * 0.5f;
        if (topY < minY || topY > maxY)
        {
            return false;
        }

        outHit.Position = Vector3(cylinder.Center.x, topY, cylinder.Center.z);
        outHit.Height = topY;
        outHit.Normal = Vector3::Up;
        outHit.Type = SurfaceType::Platform;
        return true;
    }

    bool FindRampSupportBySamples(
        const RampCollider& ramp,
        const Vector3& position,
        float sampleRadius,
        int minimumSamples,
        SurfaceHit& outHit)
    {
        const bool isUpright = IsUpright(ramp.BroadPhaseBounds);
        const Vector3& axisX = isUpright ? ramp.BroadPhaseBounds.AxisX : Vector3::Right;
        const Vector3& axisZ = isUpright ? ramp.BroadPhaseBounds.AxisZ : Vector3::Backward;
        const SamplePoints points = BuildSamplePoints(position, axisX, axisZ, sampleRadius);

        SurfaceHit centerHit{};
        SurfaceHit accumulatedHit{};
        int supportSamples = 0;
        bool isCenterHitPresent = false;
        for (std::size_t index = 0; index < kSampleCount; ++index)
        {
            SurfaceHit hit{};
            if (!FindRampSurfaceInternal(ramp, points[index], hit))
            {
                continue;
            }

            if (index == 0)
            {
                centerHit = hit;
                isCenterHitPresent = true;
            }
            accumulatedHit.Position += hit.Position;
            accumulatedHit.Height += hit.Height;
            accumulatedHit.Normal += hit.Normal;
            ++supportSamples;
        }

        if (supportSamples < minimumSamples)
        {
            return false;
        }
        if (isCenterHitPresent)
        {
            outHit = centerHit;
            return true;
        }

        outHit.Position = accumulatedHit.Position / static_cast<float>(supportSamples);
        outHit.Height = accumulatedHit.Height / static_cast<float>(supportSamples);
        outHit.Normal = accumulatedHit.Normal;
        outHit.Normal.Normalize();
        outHit.Type = SurfaceType::Ramp;
        return true;
    }

    
    bool FindRampSupportSurface(const RampCollider& ramp, const Vector3& worldPosition, SurfaceHit& outHit)
    {

        if (!IsUpright(ramp.BroadPhaseBounds))
        {
            return FindRampSurfaceInternal(ramp, worldPosition, outHit);
        }

        const Vector3 offset = worldPosition - ramp.BasePosition;
        const float localX = std::clamp(offset.Dot(ramp.BroadPhaseBounds.AxisX), -ramp.Width * 0.5f, ramp.Width * 0.5f);
        const float localZ =
            std::clamp(offset.Dot(ramp.BroadPhaseBounds.AxisZ), -ramp.BottomLength * 0.5f, ramp.BottomLength * 0.5f);
        const Vector3 supportPoint =
            ramp.BasePosition + ramp.BroadPhaseBounds.AxisX * localX + ramp.BroadPhaseBounds.AxisZ * localZ;
        return FindRampSurfaceInternal(ramp, supportPoint, outHit);
    }

    bool CastDown(const BoundingBoxOBB& box, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit)
    {
        SurfaceHit hit{};
        if (!FindUpperSurface(BuildBoxPlanes(box), position, SurfaceType::Platform, hit) ||
            hit.Height > topY || hit.Height < bottomY)
        {
            return false;
        }
        outHit = hit;
        return true;
    }

    bool CastDown(const BoundingCylinder& cylinder, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit)
    {
        const float deltaX = position.x - cylinder.Center.x;
        const float deltaZ = position.z - cylinder.Center.z;
        const float capY = cylinder.Center.y + cylinder.Height * 0.5f;
        if (deltaX * deltaX + deltaZ * deltaZ > cylinder.Radius * cylinder.Radius || capY > topY || capY < bottomY)
        {
            return false;
        }
        outHit = {{position.x, capY, position.z}, Vector3::Up, capY, SurfaceType::Platform};
        return true;
    }

    bool CastDown(const RampCollider& ramp, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit)
    {
        SurfaceHit hit{};
        if (!FindUpperSurface(ramp.Planes, position, SurfaceType::Ramp, hit) || hit.Height > topY || hit.Height < bottomY)
        {
            return false;
        }
        outHit = hit;
        return true;
    }

    bool CastDown(const QuadCollider& surface, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit)
    {
        return FindTerrainSurface(surface, position, bottomY, topY, outHit);
    }

    bool CastDown(const HeightfieldCollider& field, const Vector3& position, float, float bottomY, SurfaceHit& outHit)
    {
        float height = 0.0f;
        Vector3 normal = Vector3::Up;
        if (!FindHeightfieldSurface(field, position, height, normal) || height < bottomY)
        {
            return false;
        }
        outHit = {{position.x, height, position.z}, normal, height, SurfaceType::Terrain};
        return true;
    }

    bool CastDown(const StageCollisionData& collision, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit)
    {
        bool isFound = false;
        SurfaceHit hit{};
        const auto accept = [&](bool isHit)
        {
            if (isHit && (!isFound || hit.Height > outHit.Height))
            {
                outHit = hit;
                isFound = true;
            }
        };
        for (const QuadCollider& surface : collision.WalkableSurfaces)
        {
            accept(CastDown(surface, position, topY, bottomY, hit));
        }
        for (const Collider& platform : collision.Platforms)
        {
            accept(platform.type == ColliderType::OBB ? CastDown(platform.obb, position, topY, bottomY, hit) :
                platform.type == ColliderType::Cylinder && CastDown(platform.cylinder, position, topY, bottomY, hit));
        }
        for (const RampCollider& ramp : collision.Ramps)
        {
            accept(CastDown(ramp, position, topY, bottomY, hit));
        }
        for (const HeightfieldCollider& field : collision.Heightfields)
        {
            accept(CastDown(field, position, topY, bottomY, hit));
        }
        return isFound;
    }

    void DebugVerifyCastDown(const StageCollisionData& collision)
    {
        // 既存の線分判定と、各形状の数点で入口の高さが一致するかを見る。
        const auto check = [](const auto& shape, const Vector3& point)
        {
            const float topY = point.y + 100.0f;
            const float bottomY = point.y - 100.0f;
            SurfaceHit hit{};
            const bool isCastHit = CastDown(shape, point, topY, bottomY, hit);
            float hitT = 0.0f;
            bool isSegmentHit = false;
            const Segment segment{{point.x, topY, point.z}, {point.x, bottomY, point.z}};
            if constexpr (std::is_same_v<std::decay_t<decltype(shape)>, BoundingBoxOBB>)
            {
                isSegmentHit = CollisionSegmentOBB(segment, shape, &hitT);
            }
            else if constexpr (std::is_same_v<std::decay_t<decltype(shape)>, BoundingCylinder>)
            {
                isSegmentHit = CollisionSegmentCylinder(segment, shape, &hitT);
            }
            else
            {
                isSegmentHit = CollisionSegmentRamp(segment, shape, &hitT);
            }
            assert(isCastHit == isSegmentHit);
            assert(!isCastHit || std::abs(hit.Height - (topY - (topY - bottomY) * hitT)) <= 1.0e-3f);
            (void)isCastHit;
            (void)isSegmentHit;
        };
        const auto checkBox = [&](const auto& shape, const BoundingBoxOBB& bounds)
        {
            check(shape, bounds.WorldCenter);
            for (const float sign : {-0.25f, 0.25f})
            {
                check(shape, bounds.WorldCenter + bounds.AxisX * (bounds.LengthX * sign));
                check(shape, bounds.WorldCenter + bounds.AxisZ * (bounds.LengthZ * sign));
            }
        };
        for (const Collider& platform : collision.Platforms)
        {
            if (platform.type == ColliderType::OBB)
            {
                checkBox(platform.obb, platform.obb);
            }
            else if (platform.type == ColliderType::Cylinder)
            {
                check(platform.cylinder, platform.cylinder.Center);
                check(platform.cylinder, platform.cylinder.Center + Vector3(platform.cylinder.Radius * 0.5f, 0.0f, 0.0f));
            }
        }
        for (const RampCollider& ramp : collision.Ramps)
        {
            checkBox(ramp, ramp.BroadPhaseBounds);
        }
    }
}
