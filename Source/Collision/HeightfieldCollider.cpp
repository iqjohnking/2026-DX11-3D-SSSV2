#include "Collision/HeightfieldCollider.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>

namespace
{
    struct HeightfieldSample
    {
        double Height;
        float SlopeX;
        float SlopeZ;
    };

    HeightfieldSample SampleGrid(const HeightfieldGrid& grid, double x, double z)
    {
        const int ix = static_cast<int>(std::clamp(x, 0.0, static_cast<double>(grid.CountX - 2)));
        const int iz = static_cast<int>(std::clamp(z, 0.0, static_cast<double>(grid.CountZ - 2)));
        const double fx = std::clamp(x - ix, 0.0, 1.0);
        const double fz = std::clamp(z - iz, 0.0, 1.0);
        const std::size_t row = static_cast<std::size_t>(iz) * grid.CountX;
        const std::size_t nextRow = row + grid.CountX;
        const float a = grid.Heights[row + ix];           // (x0, z0)
        const float b = grid.Heights[nextRow + ix];       // (x0, z1)
        const float c = grid.Heights[nextRow + ix + 1];   // (x1, z1)
        const float d = grid.Heights[row + ix + 1];       // (x1, z0)
        // 三角形 (a,b,c) と (a,c,d)。HeightfieldMesh の索引と同じ分け方。
        if (fz >= fx)
        {
            return {a + (c - b) * fx + (b - a) * fz, c - b, b - a};
        }
        return {a + (d - a) * fx + (c - d) * fz, d - a, c - d};
    }

    bool ClipGridAxis(double origin, double delta, double edge, double& enterT, double& exitT)
    {
        if (!std::isfinite(origin) || !std::isfinite(delta))
        {
            return false;
        }
        if (delta == 0.0)
        {
            return origin >= 0.0 && origin <= edge;
        }
        const double firstT = -origin / delta;
        const double lastT = (edge - origin) / delta;
        enterT = std::max(enterT, std::min(firstT, lastT));
        exitT = std::min(exitT, std::max(firstT, lastT));
        return enterT <= exitT;
    }

    struct GridLineCrossing
    {
        double Origin;
        double Delta;
        double Line = 0.0;
        double Step = 0.0;
        double NextT = std::numeric_limits<double>::infinity();

        void Start(double enterT)
        {
            if (Delta > 0.0)
            {
                Line = std::floor(Origin + Delta * enterT);
                Step = 1.0;
            }
            else if (Delta < 0.0)
            {
                Line = std::ceil(Origin + Delta * enterT);
                Step = -1.0;
            }
            else
            {
                return;
            }
            Advance();
        }

        void Advance()
        {
            Line += Step;
            NextT = (Line - Origin) / Delta;
        }
    };
}

Vector3 HeightfieldGrid::GetPoint(int x, int z) const
{
    return Vector3(-Width * 0.5f + GetCellX() * static_cast<float>(x),
        Heights[static_cast<std::size_t>(z) * CountX + x],
        -Depth * 0.5f + GetCellZ() * static_cast<float>(z));
}

bool HeightfieldGrid::Sample(float x, float z, float& outHeight, Vector3& outNormal) const
{
    if (CountX < 2 || CountZ < 2)
    {
        return false;
    }
    const float cellX = GetCellX();
    const float cellZ = GetCellZ();
    const float gridX = (x + Width * 0.5f) / cellX;
    const float gridZ = (z + Depth * 0.5f) / cellZ;
    constexpr float kEdge = 1.0e-4f;
    if (!(gridX >= -kEdge && gridZ >= -kEdge && gridX <= CountX - 1 + kEdge && gridZ <= CountZ - 1 + kEdge))
    {
        return false;
    }
    const HeightfieldSample sample = SampleGrid(*this, gridX, gridZ);
    outHeight = static_cast<float>(sample.Height);
    outNormal = Vector3(-sample.SlopeX / cellX, 1.0f, -sample.SlopeZ / cellZ);
    outNormal.Normalize();
    return true;
}

bool FindHeightfieldSurface(const HeightfieldCollider& field, const Vector3& worldPosition, float& outHeight, Vector3& outNormal)
{
    if (!field.Grid)
    {
        return false;
    }
    const Vector3 local = Vector3::Transform(worldPosition, field.InverseWorld);
    float height = 0.0f;
    Vector3 normal;
    if (!field.Grid->Sample(local.x, local.z, height, normal))
    {
        return false;
    }
    // 地形は Yaw と正の拡大率だけなので、ローカルの真上はワールドでも真上になる。
    outHeight = Vector3::Transform(Vector3(local.x, height, local.z), field.World).y;
    outNormal = Vector3::TransformNormal(normal, field.InverseWorld.Transpose());
    outNormal.Normalize();
    return true;
}

bool IsBelowHeightfields(std::span<const Vector3> points, std::span<const HeightfieldCollider> fields)
{
    if (points.empty()) return false;

    Vector3 min = points.front();
    Vector3 max = min;
    for (const Vector3& point : points)
    {
        min = Vector3::Min(min, point);
        max = Vector3::Max(max, point);
    }
    const Vector3 corners[] = {{min.x, max.y, min.z}, {max.x, max.y, min.z}, {min.x, max.y, max.z}, {max.x, max.y, max.z}};
    // 四隅がどれかの面の上にあれば足元は全て覆われているとみなす。高度場どうしは隙間なく並べる前提。
    bool isCovered[std::size(corners)] = {};
    for (const HeightfieldCollider& field : fields)
    {
        if (!field.Grid || field.Grid->CountX < 2 || field.Grid->CountZ < 2) continue;

        const HeightfieldGrid& grid = *field.Grid;
        Vector3 localMin;
        Vector3 localMax;
        for (std::size_t i = 0; i < std::size(corners); ++i)
        {
            const Vector3 local = Vector3::Transform(corners[i], field.InverseWorld);
            localMin = (i == 0) ? local : Vector3::Min(localMin, local);
            localMax = (i == 0) ? local : Vector3::Max(localMax, local);
            float height = 0.0f;
            Vector3 normal;
            isCovered[i] = isCovered[i] || grid.Sample(local.x, local.z, height, normal);
        }
        // 触れるマスの端まで広げる。面は格子の頂点の間に収まるため、頂点が全て高ければ途中の面も高い。
        const int startX = static_cast<int>(std::max(0.0f, std::floor((localMin.x + grid.Width * 0.5f) / grid.GetCellX())));
        const int startZ = static_cast<int>(std::max(0.0f, std::floor((localMin.z + grid.Depth * 0.5f) / grid.GetCellZ())));
        const int endX = static_cast<int>(std::min(static_cast<float>(grid.CountX - 1), std::ceil((localMax.x + grid.Width * 0.5f) / grid.GetCellX())));
        const int endZ = static_cast<int>(std::min(static_cast<float>(grid.CountZ - 1), std::ceil((localMax.z + grid.Depth * 0.5f) / grid.GetCellZ())));
        for (int z = startZ; z <= endZ; ++z)
        {
            for (int x = startX; x <= endX; ++x)
            {
                if (!(grid.Heights[static_cast<std::size_t>(z) * grid.CountX + x] > localMax.y)) return false;
            }
        }
    }
    return std::ranges::all_of(isCovered, [](bool isInside) { return isInside; });
}

bool CollisionSegmentHeightfield(const Segment& segment, const HeightfieldCollider& field, float* hitT)
{
    if (!field.Grid)
    {
        return false;
    }
    const HeightfieldGrid& grid = *field.Grid;
    // アフィン変換なので、ローカルの線段上の割合はワールドと同じ。
    const Vector3 start = Vector3::Transform(segment.StartPoint, field.InverseWorld);
    const Vector3 end = Vector3::Transform(segment.EndPoint, field.InverseWorld);
    if (grid.CountX < 2 || grid.CountZ < 2 || !std::isfinite(start.y) || !std::isfinite(end.y))
    {
        return false;
    }

    const double cellX = grid.GetCellX();
    const double cellZ = grid.GetCellZ();
    const double originX = (start.x + grid.Width * 0.5) / cellX;
    const double originZ = (start.z + grid.Depth * 0.5) / cellZ;
    const double deltaX = (static_cast<double>(end.x) - start.x) / cellX;
    const double deltaZ = (static_cast<double>(end.z) - start.z) / cellZ;
    double enterT = 0.0;
    double exitT = 1.0;
    if (!ClipGridAxis(originX, deltaX, grid.CountX - 1, enterT, exitT) ||
        !ClipGridAxis(originZ, deltaZ, grid.CountZ - 1, enterT, exitT))
    {
        return false;
    }

    const auto getGap = [&](double t)
    {
        const double y = std::lerp(static_cast<double>(start.y), static_cast<double>(end.y), t);
        const HeightfieldSample sample = SampleGrid(grid, originX + deltaX * t, originZ + deltaZ * t);
        return y - sample.Height;
    };

    // 格子座標で x、z、z-x の整数線を辿ると、格子の辺と各マスの対角線を通過順に調べられる。
    GridLineCrossing crossings[] = {{originX, deltaX}, {originZ, deltaZ}, {originZ - originX, deltaZ - deltaX}};
    for (GridLineCrossing& crossing : crossings)
    {
        crossing.Start(enterT);
    }

    // 格子に入った時点で面以下なら、入口が最初の衝突点になる。
    double t = enterT;
    double gap = getGap(t);
    while (gap > 0.0)
    {
        const double nextT = std::max(t, std::min({exitT, crossings[0].NextT, crossings[1].NextT, crossings[2].NextT}));
        const double nextGap = getGap(nextT);
        if (nextGap <= 0.0)
        {
            // 三角面内では高さの差が線形なので、最初に差がゼロになる位置を求める。
            t = std::lerp(t, nextT, gap / (gap - nextGap));
            break;
        }
        if (nextT >= exitT)
        {
            return false;
        }
        for (GridLineCrossing& crossing : crossings)
        {
            if (crossing.NextT <= nextT)
            {
                crossing.Advance();
            }
        }
        t = nextT;
        gap = nextGap;
    }
    if (hitT)
    {
        *hitT = static_cast<float>(t);
    }
    return true;
}

bool IsCollisionSphereHeightfield(const CollisionBoundingSphere& sphere, const HeightfieldCollider& field)
{
    // shortcut: 中心の真下の高さだけで比べる。急斜面の横から触れる球は見落とす。精密な判定が要れば最近点を求める。
    float height = 0.0f;
    Vector3 normal;
    return FindHeightfieldSurface(field, sphere.Center, height, normal) && sphere.Center.y - sphere.Radius <= height;
}

bool IsCollisionCapsuleHeightfield(const BoundingCapsule& capsule, const HeightfieldCollider& field)
{
    return IsCollisionSphereHeightfield({capsule.StartPoint, capsule.Radius}, field) ||
        IsCollisionSphereHeightfield({capsule.EndPoint, capsule.Radius}, field);
}
