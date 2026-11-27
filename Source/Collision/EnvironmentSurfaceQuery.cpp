#include "Collision/EnvironmentSurfaceQuery.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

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
                IsPlatformSupported(platform.obb, worldPosition, 0.0f, 1) &&
                FindPlatformTopSurface(platform.obb, minY, maxY, hit))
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

    bool IsPlatformSupported(const BoundingBoxOBB& box, const Vector3& position, float sampleRadius, int minimumSamples)
    {
        const SamplePoints points = BuildSamplePoints(position, box.AxisX, box.AxisZ, sampleRadius);
        int supportSamples = 0;
        for (const Vector3& point : points)
        {
            const Vector3 offset = point - box.WorldCenter;
            if (std::abs(offset.Dot(box.AxisX)) <= box.LengthX * 0.5f &&
                std::abs(offset.Dot(box.AxisZ)) <= box.LengthZ * 0.5f && ++supportSamples >= minimumSamples)
            {
                return true;
            }
        }
        return false;
    }

    bool FindPlatformTopSurface(const BoundingBoxOBB& box, float minY, float maxY, SurfaceHit& outHit)
    {
        const float topY = box.WorldCenter.y + box.LengthY * 0.5f;
        if (topY < minY || topY > maxY)
        {
            return false;
        }
        outHit.Position = Vector3(box.WorldCenter.x, topY, box.WorldCenter.z);
        outHit.Height = topY;
        outHit.Normal = Vector3::Up;
        outHit.Type = SurfaceType::Platform;
        return true;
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
        const SamplePoints points =
            BuildSamplePoints(position, ramp.BroadPhaseBounds.AxisX, ramp.BroadPhaseBounds.AxisZ, sampleRadius);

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

        const Vector3 offset = worldPosition - ramp.BasePosition;
        const float localX = std::clamp(offset.Dot(ramp.BroadPhaseBounds.AxisX), -ramp.Width * 0.5f, ramp.Width * 0.5f);
        const float localZ =
            std::clamp(offset.Dot(ramp.BroadPhaseBounds.AxisZ), -ramp.BottomLength * 0.5f, ramp.BottomLength * 0.5f);
        const Vector3 supportPoint =
            ramp.BasePosition + ramp.BroadPhaseBounds.AxisX * localX + ramp.BroadPhaseBounds.AxisZ * localZ;
        return FindRampSurfaceInternal(ramp, supportPoint, outHit);
    }
}
