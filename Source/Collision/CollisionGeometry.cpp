#include "Collision/CollisionGeometry.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>
#include <vector>


namespace
{
constexpr float kEpsilon = 1.0e-6f;

// 候補の中で最も近い線分上の点と三角形上の点の組を保持する。
struct ClosestPointPair
{
    float DistanceSq = std::numeric_limits<float>::max();
    Vector3 SegmentPoint = Vector3::Zero;
    Vector3 TrianglePoint = Vector3::Zero;
    bool IsFound = false;

    void Consider(const Vector3& segmentPoint, const Vector3& trianglePoint)
    {
        const float distanceSq = (segmentPoint - trianglePoint).LengthSquared();
        if (distanceSq >= DistanceSq) return;

        DistanceSq = distanceSq;
        SegmentPoint = segmentPoint;
        TrianglePoint = trianglePoint;
        IsFound = true;
    }
};

// ワールド座標を OBB の中心と軸に対する局所座標へ変換する。
Vector3 ToObbLocal(const BoundingBoxOBB& obb, const Vector3& worldPoint)
{
    const Vector3 offset = worldPoint - obb.WorldCenter;
    return Vector3(offset.Dot(obb.AxisX), offset.Dot(obb.AxisY), offset.Dot(obb.AxisZ));
}

// 面の法線の Y 成分が、呼び出し側の許可範囲に入るか。
bool IsRampFaceAllowed(const RampCollider& ramp, std::size_t planeIndex, float minFaceNormalY, float maxFaceNormalY)
{
    const float normalY = ramp.Planes[planeIndex].Normal.y;
    return normalY >= minFaceNormalY && normalY <= maxFaceNormalY;
}

// 斜面の局所座標（幅・高さ・奥行き）をワールド座標へ変換する。
Vector3 RampLocalToWorld(const RampCollider& ramp, float x, float y, float z)
{
    return ramp.BasePosition + ramp.BroadPhaseBounds.AxisX * x + ramp.BroadPhaseBounds.AxisY * y +
           ramp.BroadPhaseBounds.AxisZ * z;
}

float ClampFloat(float value, float minValue, float maxValue)
{
    return std::clamp(value, minValue, maxValue);
}

Vector3 SafeNormalize(const Vector3& value)
{
    if (value.LengthSquared() <= kEpsilon * kEpsilon)
    {
        return Vector3(0.0f, 0.0f, 0.0f);
    }

    Vector3 result = value;
    result.Normalize();
    return result;
}

Vector3 GetPlaneNormal(const CollisionPlane& plane)
{
    Vector3 normal = SafeNormalize(plane.Normal);
    if (normal.LengthSquared() <= kEpsilon * kEpsilon)
    {
        return Vector3(0.0f, 1.0f, 0.0f);
    }
    return normal;
}

float ProjectOBB(const BoundingBoxOBB& obb, const Vector3& axis)
{
    return std::abs(axis.Dot(obb.AxisX)) * (obb.LengthX * 0.5f) + std::abs(axis.Dot(obb.AxisY)) * (obb.LengthY * 0.5f) +
           std::abs(axis.Dot(obb.AxisZ)) * (obb.LengthZ * 0.5f);
}

bool IsOverlappingOnAxis(const BoundingBoxOBB& obbA, const BoundingBoxOBB& obbB, const Vector3& axis)
{
    if (axis.LengthSquared() <= kEpsilon * kEpsilon)
    {
        return true;
    }

    Vector3 normalizedAxis = SafeNormalize(axis);
    Vector3 distance = obbB.WorldCenter - obbA.WorldCenter;

    float centerDistance = std::abs(distance.Dot(normalizedAxis));
    float radiusA = ProjectOBB(obbA, normalizedAxis);
    float radiusB = ProjectOBB(obbB, normalizedAxis);

    return centerDistance <= radiusA + radiusB;
}

bool IntersectSlab(float start, float direction, float minValue, float maxValue, float& tMin, float& tMax)
{
    if (std::abs(direction) <= kEpsilon)
    {
        return start >= minValue && start <= maxValue;
    }

    float invDirection = 1.0f / direction;
    float t1 = (minValue - start) * invDirection;
    float t2 = (maxValue - start) * invDirection;

    if (t1 > t2)
    {
        std::swap(t1, t2);
    }

    tMin = std::max(tMin, t1);
    tMax = std::min(tMax, t2);

    return tMin <= tMax;
}

bool IsPointInTriangle(const Vector3& point, const Vector3& a, const Vector3& b, const Vector3& c)
{
    const Vector3 v0 = b - a;
    const Vector3 v1 = c - a;
    const Vector3 v2 = point - a;
    const float dot00 = v0.Dot(v0);
    const float dot01 = v0.Dot(v1);
    const float dot02 = v0.Dot(v2);
    const float dot11 = v1.Dot(v1);
    const float dot12 = v1.Dot(v2);
    const float denominator = dot00 * dot11 - dot01 * dot01;
    if (std::abs(denominator) <= kEpsilon)
    {
        return false;
    }

    const float inverseDenominator = 1.0f / denominator;
    const float u = (dot11 * dot02 - dot01 * dot12) * inverseDenominator;
    const float v = (dot00 * dot12 - dot01 * dot02) * inverseDenominator;
    return u >= -kEpsilon && v >= -kEpsilon && u + v <= 1.0f + kEpsilon;
}

Vector3 ClosestPointOnTriangle(const Vector3& point, const Vector3& a, const Vector3& b, const Vector3& c)
{
    const Vector3 ab = b - a;
    const Vector3 ac = c - a;
    const Vector3 ap = point - a;
    const float d1 = ab.Dot(ap);
    const float d2 = ac.Dot(ap);
    if (d1 <= 0.0f && d2 <= 0.0f)
    {
        return a;
    }

    const Vector3 bp = point - b;
    const float d3 = ab.Dot(bp);
    const float d4 = ac.Dot(bp);
    if (d3 >= 0.0f && d4 <= d3)
    {
        return b;
    }

    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f)
    {
        return a + ab * (d1 / (d1 - d3));
    }

    const Vector3 cp = point - c;
    const float d5 = ab.Dot(cp);
    const float d6 = ac.Dot(cp);
    if (d6 >= 0.0f && d5 <= d6)
    {
        return c;
    }

    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f)
    {
        return a + ac * (d2 / (d2 - d6));
    }

    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && d4 - d3 >= 0.0f && d5 - d6 >= 0.0f)
    {
        const Vector3 bc = c - b;
        const float edgeWeight = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return b + bc * edgeWeight;
    }

    const float denominator = 1.0f / (va + vb + vc);
    const float v = vb * denominator;
    const float w = vc * denominator;
    return a + ab * v + ac * w;
}

float SqDistSegmentTriangle(
    const Segment& segment,
    const Vector3& a,
    const Vector3& b,
    const Vector3& c,
    Vector3& outSegmentPoint,
    Vector3& outTrianglePoint)
{
    ClosestPointPair best;
    best.Consider(segment.StartPoint, ClosestPointOnTriangle(segment.StartPoint, a, b, c));
    best.Consider(segment.EndPoint, ClosestPointOnTriangle(segment.EndPoint, a, b, c));

    const Segment triangleEdges[3] = {
        {a, b},
        {b, c},
        {c, a},
    };
    for (const Segment& edge : triangleEdges)
    {
        float segmentT = 0.0f;
        float edgeT = 0.0f;
        Vector3 segmentPoint = Vector3::Zero;
        Vector3 edgePoint = Vector3::Zero;
        ClosestPtSegmentSegment(segment, edge, segmentT, edgeT, segmentPoint, edgePoint);
        best.Consider(segmentPoint, edgePoint);
    }
    // 有限な候補がない場合、出力は変更しない。
    if (best.IsFound)
    {
        outSegmentPoint = best.SegmentPoint;
        outTrianglePoint = best.TrianglePoint;
    }
    return best.DistanceSq;
}

float SignedDistanceToPlane(const Vector3& point, const CollisionPlane& plane)
{
    return (point - plane.Point).Dot(plane.Normal);
}

BoundingCapsule TranslateCapsule(const BoundingCapsule& capsule, const Vector3& displacement)
{
    BoundingCapsule moved = capsule;
    moved.StartPoint += displacement;
    moved.EndPoint += displacement;
    return moved;
}

template <class VertexType, class PositionAccessor>
BoundingBoxAABB CalcVertexBounds(const std::vector<VertexType>& vertices, PositionAccessor positionOf)
{
    if (vertices.empty())
    {
        return BoundingBoxAABB{};
    }
    BoundingBoxAABB bounds{};
    bounds.Min = bounds.Max = positionOf(vertices.front());
    for (const Vector3& vertex : vertices)
    {
        const Vector3& position = positionOf(vertex);
        bounds.Min.x = std::min(bounds.Min.x, position.x);
        bounds.Min.y = std::min(bounds.Min.y, position.y);
        bounds.Min.z = std::min(bounds.Min.z, position.z);
        bounds.Max.x = std::max(bounds.Max.x, position.x);
        bounds.Max.y = std::max(bounds.Max.y, position.y);
        bounds.Max.z = std::max(bounds.Max.z, position.z);
    }
    return bounds;
}
}

// ===== 形状を作る =====

BoundingBoxAABB SetAABB(const Vector3& centerPosition, float width, float height, float depth)
{
    width = std::abs(width);
    height = std::abs(height);
    depth = std::abs(depth);

    BoundingBoxAABB aabb{};
    aabb.Min =
        Vector3(centerPosition.x - width * 0.5f, centerPosition.y - height * 0.5f, centerPosition.z - depth * 0.5f);

    aabb.Max =
        Vector3(centerPosition.x + width * 0.5f, centerPosition.y + height * 0.5f, centerPosition.z + depth * 0.5f);

    return aabb;
}

BoundingBoxOBB SetOBB(const Vector3& rotation, const Vector3& centerPosition, float width, float height, float depth)
{
    const Matrix rotationMatrix = Matrix::CreateFromYawPitchRoll(rotation.y, rotation.x, rotation.z);
    return SetOBB(rotationMatrix, centerPosition, width, height, depth);
}

BoundingBoxOBB SetOBB(const Matrix& rotation, const Vector3& centerPosition, float width, float height, float depth)
{
    BoundingBoxOBB obb{};

    obb.Center = Vector3(0.0f, 0.0f, 0.0f);
    obb.WorldCenter = centerPosition;

    obb.LengthX = std::abs(width);
    obb.LengthY = std::abs(height);
    obb.LengthZ = std::abs(depth);

    obb.AxisX = SafeNormalize(Vector3(rotation._11, rotation._12, rotation._13));
    obb.AxisY = SafeNormalize(Vector3(rotation._21, rotation._22, rotation._23));
    obb.AxisZ = SafeNormalize(Vector3(rotation._31, rotation._32, rotation._33));

    return obb;
}

BoundingBoxOBB SetOBBFromAABB(
    const BoundingBoxAABB& localAABB,
    const Vector3& position,
    const Vector3& rotation,
    const Vector3& scale)
{
    Vector3 localCenter = (localAABB.Min + localAABB.Max) * 0.5f;
    Vector3 localSize = localAABB.Max - localAABB.Min;

    Matrix scaleMatrix = Matrix::CreateScale(scale.x, scale.y, scale.z);
    Matrix rotationMatrix = Matrix::CreateFromYawPitchRoll(rotation.y, rotation.x, rotation.z);
    Matrix translationMatrix = Matrix::CreateTranslation(position.x, position.y, position.z);
    Matrix worldMatrix = scaleMatrix * rotationMatrix * translationMatrix;

    Vector3 worldCenter = Vector3::Transform(localCenter, worldMatrix);

    return SetOBB(rotation, worldCenter, localSize.x * scale.x, localSize.y * scale.y, localSize.z * scale.z);
}

RampCollider SetRamp(
    const Vector3& basePosition,
    float yaw,
    float width,
    float height,
    float bottomLength,
    float topLength,
    float topPosition)
{
    return SetRamp(basePosition, Matrix::CreateFromYawPitchRoll(yaw, 0.0f, 0.0f), width, height, bottomLength, topLength, topPosition);
}

RampCollider SetRamp(
    const Vector3& basePosition,
    const Matrix& rotation,
    float width,
    float height,
    float bottomLength,
    float topLength,
    float topPosition)
{
    return SetFrustum(basePosition, rotation, width, height, bottomLength, width, std::max(topLength, kEpsilon), topPosition);
}

RampCollider SetFrustum(
    const Vector3& basePosition,
    const Matrix& rotation,
    float width,
    float height,
    float bottomLength,
    float topWidth,
    float topLength,
    float topPosition)
{
    RampCollider ramp;
    ramp.Width = std::max(width, kEpsilon);
    ramp.Height = std::max(height, kEpsilon);
    ramp.BottomLength = std::max(bottomLength, kEpsilon);
    ramp.TopLength = std::clamp(topLength, 0.0f, ramp.BottomLength);
    ramp.TopPosition = std::clamp(topPosition, 0.0f, 1.0f);
    ramp.BasePosition = basePosition;
    ramp.BroadPhaseBounds = SetOBB(rotation, basePosition, ramp.Width, ramp.Height, ramp.BottomLength);
    ramp.BroadPhaseBounds.WorldCenter = basePosition + ramp.BroadPhaseBounds.AxisY * (ramp.Height * 0.5f);
    const float bottomStartZ = -ramp.BottomLength * 0.5f;
    const float bottomEndZ = ramp.BottomLength * 0.5f;
    const float topStartZ = bottomStartZ + (ramp.BottomLength - ramp.TopLength) * ramp.TopPosition;
    const float topEndZ = topStartZ + ramp.TopLength;
    const float halfWidth = ramp.Width * 0.5f;
    const float topHalfWidth = std::clamp(topWidth, 0.0f, ramp.Width) * 0.5f;
    ramp.Vertices = {
        RampLocalToWorld(ramp, -halfWidth, 0.0f, bottomStartZ),
        RampLocalToWorld(ramp, halfWidth, 0.0f, bottomStartZ),
        RampLocalToWorld(ramp, halfWidth, 0.0f, bottomEndZ),
        RampLocalToWorld(ramp, -halfWidth, 0.0f, bottomEndZ),
        RampLocalToWorld(ramp, -topHalfWidth, ramp.Height, topStartZ),
        RampLocalToWorld(ramp, topHalfWidth, ramp.Height, topStartZ),
        RampLocalToWorld(ramp, topHalfWidth, ramp.Height, topEndZ),
        RampLocalToWorld(ramp, -topHalfWidth, ramp.Height, topEndZ),
    };

    Vector3 interior = Vector3::Zero;
    for (const Vector3& vertex : ramp.Vertices)
    {
        interior += vertex;
    }
    interior /= static_cast<float>(ramp.Vertices.size());
    constexpr std::size_t planeVertices[RampCollider::PlaneCount][3] = {
        {0, 1, 4}, 
        {3, 7, 2}, 
        {4, 5, 7}, 
        {0, 3, 1}, 
        {0, 4, 3}, 
        {1, 2, 5}, 
    };
    for (std::size_t planeIndex = 0; planeIndex < RampCollider::PlaneCount; ++planeIndex)
    {
        // 頂点に縮んだ上面には平面がない。既存の側面を重ねて六面の判定を共用する。
        if (planeIndex == 2 && (topHalfWidth == 0.0f || ramp.TopLength == 0.0f))
        {
            ramp.Planes[planeIndex] = ramp.Planes[0];
            continue;
        }
        const Vector3& a = ramp.Vertices[planeVertices[planeIndex][0]];
        const Vector3& b = ramp.Vertices[planeVertices[planeIndex][1]];
        const Vector3& c = ramp.Vertices[planeVertices[planeIndex][2]];
        Vector3 normal = (b - a).Cross(c - a);
        normal.Normalize();
        if (normal.Dot(interior - a) > 0.0f)
        {
            normal *= -1.0f;
        }
        ramp.Planes[planeIndex] = CollisionPlane{a, normal};
    }
    return ramp;
}

BoundingBoxAABB CalcAABB(const std::vector<Vector3>& vertices)
{
    return CalcVertexBounds(vertices, [](const Vector3& vertex) -> const Vector3& { return vertex; });
}

BoundingBoxAABB CalcAABB(const std::vector<Vector3>& vertices, const Matrix& worldMatrix)
{
    if (vertices.empty())
    {
        return BoundingBoxAABB{};
    }

    std::vector<Vector3> transformedVertices;
    transformedVertices.reserve(vertices.size());

    for (const Vector3& vertex : vertices)
    {
        transformedVertices.emplace_back(Vector3::Transform(vertex, worldMatrix));
    }

    return CalcAABB(transformedVertices);
}

BoundingBoxAABB TransformAABB(const BoundingBoxAABB& localAABB, const Matrix& worldMatrix)
{
    std::vector<Vector3> corners = GetCorners(localAABB);
    return CalcAABB(corners, worldMatrix);
}

CollisionBoundingSphere CalcBoundingSphere(const std::vector<Vector3>& vertices)
{
    CollisionBoundingSphere sphere{};

    if (vertices.empty())
    {
        return sphere;
    }

    BoundingBoxAABB aabb = CalcAABB(vertices);
    sphere.Center = (aabb.Min + aabb.Max) * 0.5f;

    float maxDistSq = 0.0f;
    for (const Vector3& vertex : vertices)
    {
        maxDistSq = std::max(maxDistSq, (vertex - sphere.Center).LengthSquared());
    }

    sphere.Radius = std::sqrt(maxDistSq);
    return sphere;
}

CollisionBoundingSphere CalcBoundingSphere(const std::vector<Vector3>& vertices, const Matrix& worldMatrix)
{
    if (vertices.empty())
    {
        return CollisionBoundingSphere{};
    }

    std::vector<Vector3> transformedVertices;
    transformedVertices.reserve(vertices.size());

    for (const Vector3& vertex : vertices)
    {
        transformedVertices.emplace_back(Vector3::Transform(vertex, worldMatrix));
    }

    return CalcBoundingSphere(transformedVertices);
}

std::vector<Vector3> GetCorners(const BoundingBoxAABB& box)
{
    return {
        Vector3(box.Min.x, box.Min.y, box.Min.z), Vector3(box.Max.x, box.Min.y, box.Min.z),
        Vector3(box.Min.x, box.Max.y, box.Min.z), Vector3(box.Max.x, box.Max.y, box.Min.z),
        Vector3(box.Min.x, box.Min.y, box.Max.z), Vector3(box.Max.x, box.Min.y, box.Max.z),
        Vector3(box.Min.x, box.Max.y, box.Max.z), Vector3(box.Max.x, box.Max.y, box.Max.z),
    };
}

std::vector<Vector3> GetCornersOBB(const BoundingBoxOBB& obb)
{
    Vector3 halfX = obb.AxisX * (obb.LengthX * 0.5f);
    Vector3 halfY = obb.AxisY * (obb.LengthY * 0.5f);
    Vector3 halfZ = obb.AxisZ * (obb.LengthZ * 0.5f);
    Vector3 center = obb.WorldCenter;

    return {
        center - halfX - halfY - halfZ, center + halfX - halfY - halfZ, center - halfX + halfY - halfZ,
        center + halfX + halfY - halfZ, center - halfX - halfY + halfZ, center + halfX - halfY + halfZ,
        center - halfX + halfY + halfZ, center + halfX + halfY + halfZ,
    };
}

// ===== 点・線分との距離と最近点 =====

float CalcPointLineDist(const Vector3& point, const Segment& segment, Vector3& intersectionPoint, float& t)
{
    Vector3 segmentVector = segment.EndPoint - segment.StartPoint;
    float segmentLengthSq = segmentVector.LengthSquared();

    if (segmentLengthSq <= kEpsilon * kEpsilon)
    {
        intersectionPoint = segment.StartPoint;
        t = 0.0f;
        return (point - intersectionPoint).Length();
    }

    t = (point - segment.StartPoint).Dot(segmentVector) / segmentLengthSq;
    intersectionPoint = segment.StartPoint + segmentVector * t;

    return (point - intersectionPoint).Length();
}

float CalcPointSegmentDist(const Vector3& point, const Segment& segment, Vector3& intersectionPoint, float& t)
{
    CalcPointLineDist(point, segment, intersectionPoint, t);
    t = ClampFloat(t, 0.0f, 1.0f);

    intersectionPoint = segment.StartPoint + (segment.EndPoint - segment.StartPoint) * t;
    return (point - intersectionPoint).Length();
}

float ClosestPtSegmentSegment(const Segment& seg1, const Segment& seg2, float& s, float& t, Vector3& p1, Vector3& p2)
{
    Vector3 d1 = seg1.EndPoint - seg1.StartPoint;
    Vector3 d2 = seg2.EndPoint - seg2.StartPoint;
    Vector3 r = seg1.StartPoint - seg2.StartPoint;

    float a = d1.Dot(d1);
    float e = d2.Dot(d2);
    float f = d2.Dot(r);

    if (a <= kEpsilon && e <= kEpsilon)
    {
        s = 0.0f;
        t = 0.0f;
        p1 = seg1.StartPoint;
        p2 = seg2.StartPoint;
        return (p1 - p2).Length();
    }

    if (a <= kEpsilon)
    {
        s = 0.0f;
        t = ClampFloat(f / e, 0.0f, 1.0f);
    }
    else
    {
        float c = d1.Dot(r);

        if (e <= kEpsilon)
        {
            t = 0.0f;
            s = ClampFloat(-c / a, 0.0f, 1.0f);
        }
        else
        {
            float b = d1.Dot(d2);
            float denom = a * e - b * b;

            if (std::abs(denom) > kEpsilon)
            {
                s = ClampFloat((b * f - c * e) / denom, 0.0f, 1.0f);
            }
            else
            {
                s = 0.0f;
            }

            t = (b * s + f) / e;

            if (t < 0.0f)
            {
                t = 0.0f;
                s = ClampFloat(-c / a, 0.0f, 1.0f);
            }
            else if (t > 1.0f)
            {
                t = 1.0f;
                s = ClampFloat((b - c) / a, 0.0f, 1.0f);
            }
        }
    }

    p1 = seg1.StartPoint + d1 * s;
    p2 = seg2.StartPoint + d2 * t;

    return (p1 - p2).Length();
}

float SignedDistancePointPlane(const Vector3& point, const CollisionPlane& plane)
{
    Vector3 normal = GetPlaneNormal(plane);
    return (point - plane.Point).Dot(normal);
}

void ClosestPtPointAABB(const Vector3& point, const BoundingBoxAABB& aabb, Vector3& answer)
{
    answer.x = ClampFloat(point.x, aabb.Min.x, aabb.Max.x);
    answer.y = ClampFloat(point.y, aabb.Min.y, aabb.Max.y);
    answer.z = ClampFloat(point.z, aabb.Min.z, aabb.Max.z);
}

float SqDistPointAABB(const Vector3& point, const BoundingBoxAABB& aabb)
{
    Vector3 closestPoint{};
    ClosestPtPointAABB(point, aabb, closestPoint);
    return (point - closestPoint).LengthSquared();
}

void ClosestPtPointOBB(const Vector3& point, const BoundingBoxOBB& obb, Vector3& answer)
{
    Vector3 diff = point - obb.WorldCenter;
    answer = obb.WorldCenter;

    float distanceX = diff.Dot(obb.AxisX);
    float distanceY = diff.Dot(obb.AxisY);
    float distanceZ = diff.Dot(obb.AxisZ);

    distanceX = ClampFloat(distanceX, -obb.LengthX * 0.5f, obb.LengthX * 0.5f);
    distanceY = ClampFloat(distanceY, -obb.LengthY * 0.5f, obb.LengthY * 0.5f);
    distanceZ = ClampFloat(distanceZ, -obb.LengthZ * 0.5f, obb.LengthZ * 0.5f);

    answer += obb.AxisX * distanceX;
    answer += obb.AxisY * distanceY;
    answer += obb.AxisZ * distanceZ;
}

float DistPointOBB(const Vector3& point, const BoundingBoxOBB& obb)
{
    Vector3 closestPoint{};
    ClosestPtPointOBB(point, obb, closestPoint);
    return (closestPoint - point).Length();
}

// ===== 形状どうしの重なり =====

bool IsCollisionSphere(const CollisionBoundingSphere& p1, const CollisionBoundingSphere& p2)
{
    float radiusSum = p1.Radius + p2.Radius;
    return (p1.Center - p2.Center).LengthSquared() <= radiusSum * radiusSum;
}

bool IsCollisionAABB(const BoundingBoxAABB& p1, const BoundingBoxAABB& p2)
{
    if (p1.Max.x < p2.Min.x)
    {
        return false;
    }
    if (p1.Min.x > p2.Max.x)
    {
        return false;
    }

    if (p1.Max.y < p2.Min.y)
    {
        return false;
    }
    if (p1.Min.y > p2.Max.y)
    {
        return false;
    }

    if (p1.Max.z < p2.Min.z)
    {
        return false;
    }
    if (p1.Min.z > p2.Max.z)
    {
        return false;
    }

    return true;
}

bool IsCollisionSphereAABB(const CollisionBoundingSphere& sphere, const BoundingBoxAABB& aabb)
{
    float sqDist = SqDistPointAABB(sphere.Center, aabb);
    return sqDist <= sphere.Radius * sphere.Radius;
}

bool IsCollisionSphereOBB(const CollisionBoundingSphere& sphere, const BoundingBoxOBB& obb)
{
    return DistPointOBB(sphere.Center, obb) <= sphere.Radius;
}

bool IsCollisionOBB(const BoundingBoxOBB& obbA, const BoundingBoxOBB& obbB)
{
    const Vector3 axesA[3] = {obbA.AxisX, obbA.AxisY, obbA.AxisZ};
    const Vector3 axesB[3] = {obbB.AxisX, obbB.AxisY, obbB.AxisZ};

    for (int i = 0; i < 3; ++i)
    {
        if (!IsOverlappingOnAxis(obbA, obbB, axesA[i]))
        {
            return false;
        }
        if (!IsOverlappingOnAxis(obbA, obbB, axesB[i]))
        {
            return false;
        }
    }

    for (int i = 0; i < 3; ++i)
    {
        for (int j = 0; j < 3; ++j)
        {
            if (!IsOverlappingOnAxis(obbA, obbB, axesA[i].Cross(axesB[j])))
            {
                return false;
            }
        }
    }

    return true;
}

bool IsCollisionCapsule(const BoundingCapsule& caps1, const BoundingCapsule& caps2)
{
    Segment seg1{caps1.StartPoint, caps1.EndPoint};
    Segment seg2{caps2.StartPoint, caps2.EndPoint};

    Vector3 p1{};
    Vector3 p2{};
    float s = 0.0f;
    float t = 0.0f;
    float distance = ClosestPtSegmentSegment(seg1, seg2, s, t, p1, p2);

    float radiusSum = caps1.Radius + caps2.Radius;
    return distance <= radiusSum;
}

bool IsCollisionSphereCapsule(const CollisionBoundingSphere& sphere, const BoundingCapsule& capsule)
{
    Segment segment{capsule.StartPoint, capsule.EndPoint};
    Vector3 closestPoint{};
    float t = 0.0f;
    float distance = CalcPointSegmentDist(sphere.Center, segment, closestPoint, t);

    float radiusSum = sphere.Radius + capsule.Radius;
    return distance <= radiusSum;
}

bool IsCollisionCylinder(const BoundingCylinder& cylinderA, const BoundingCylinder& cylinderB)
{
    const float deltaX = cylinderA.Center.x - cylinderB.Center.x;
    const float deltaZ = cylinderA.Center.z - cylinderB.Center.z;
    const float radiusSum = cylinderA.Radius + cylinderB.Radius;
    const float halfHeightSum = (cylinderA.Height + cylinderB.Height) * 0.5f;
    return deltaX * deltaX + deltaZ * deltaZ <= radiusSum * radiusSum &&
           std::abs(cylinderA.Center.y - cylinderB.Center.y) <= halfHeightSum;
}

bool IsCollisionSphereCylinder(const CollisionBoundingSphere& sphere, const BoundingCylinder& cylinder)
{
    const float deltaX = sphere.Center.x - cylinder.Center.x;
    const float deltaZ = sphere.Center.z - cylinder.Center.z;
    const float horizontalDistance = std::sqrt(deltaX * deltaX + deltaZ * deltaZ);
    const float radialDistance = std::max(horizontalDistance - cylinder.Radius, 0.0f);
    const float verticalDistance =
        std::max(std::abs(sphere.Center.y - cylinder.Center.y) - cylinder.Height * 0.5f, 0.0f);
    return radialDistance * radialDistance + verticalDistance * verticalDistance <= sphere.Radius * sphere.Radius;
}

bool IsCollisionCapsuleCylinderApprox(const BoundingCapsule& capsule, const BoundingCylinder& cylinder)
{
    const Vector3 center = (capsule.StartPoint + capsule.EndPoint) * 0.5f;
    return IsCollisionSphereCylinder({capsule.StartPoint, capsule.Radius}, cylinder) ||
           IsCollisionSphereCylinder({center, capsule.Radius}, cylinder) ||
           IsCollisionSphereCylinder({capsule.EndPoint, capsule.Radius}, cylinder);
}

bool IsCollisionCapsuleAABBApprox(const BoundingCapsule& capsule, const BoundingBoxAABB& aabb)
{
    Vector3 center = (capsule.StartPoint + capsule.EndPoint) * 0.5f;

    CollisionBoundingSphere s0{capsule.StartPoint, capsule.Radius};
    CollisionBoundingSphere s1{center, capsule.Radius};
    CollisionBoundingSphere s2{capsule.EndPoint, capsule.Radius};

    return IsCollisionSphereAABB(s0, aabb) || IsCollisionSphereAABB(s1, aabb) || IsCollisionSphereAABB(s2, aabb);
}

bool IsCollisionCapsuleOBBApprox(const BoundingCapsule& capsule, const BoundingBoxOBB& obb)
{
    Vector3 center = (capsule.StartPoint + capsule.EndPoint) * 0.5f;

    CollisionBoundingSphere s0{capsule.StartPoint, capsule.Radius};
    CollisionBoundingSphere s1{center, capsule.Radius};
    CollisionBoundingSphere s2{capsule.EndPoint, capsule.Radius};

    return IsCollisionSphereOBB(s0, obb) || IsCollisionSphereOBB(s1, obb) || IsCollisionSphereOBB(s2, obb);
}

bool IsCollisionCapsuleQuad(const BoundingCapsule& capsule, const QuadCollider& quad)
{
    Vector3 segmentPoint, trianglePoint;
    const Segment segment{ capsule.StartPoint, capsule.EndPoint };
    if (CollisionSegmentQuad(segment, quad.Corners.data()))
    {
        return true;
    }
    return SqDistSegmentTriangle(
        segment,
        quad.Corners[0],
        quad.Corners[1],
        quad.Corners[2],
        segmentPoint,
        trianglePoint) <= capsule.Radius * capsule.Radius ||
           SqDistSegmentTriangle(
               segment,
               quad.Corners[0],
               quad.Corners[2],
               quad.Corners[3],
               segmentPoint,
               trianglePoint) <= capsule.Radius * capsule.Radius;
}

bool IsCollisionSphereQuad(const CollisionBoundingSphere& sphere, const QuadCollider& quad)
{
    return IsCollisionCapsuleQuad({ sphere.Center, sphere.Center, sphere.Radius }, quad);
}

// ===== 平面との重なり =====

bool IsCollisionSpherePlane(const CollisionBoundingSphere& sphere, const CollisionPlane& plane)
{
    return std::abs(SignedDistancePointPlane(sphere.Center, plane)) <= sphere.Radius;
}

bool IsCollisionAABBPlane(const BoundingBoxAABB& aabb, const CollisionPlane& plane)
{
    Vector3 normal = GetPlaneNormal(plane);
    Vector3 center = (aabb.Min + aabb.Max) * 0.5f;
    Vector3 extents = (aabb.Max - aabb.Min) * 0.5f;

    float radius = extents.x * std::abs(normal.x) + extents.y * std::abs(normal.y) + extents.z * std::abs(normal.z);

    float distance = std::abs(SignedDistancePointPlane(center, plane));
    return distance <= radius;
}

bool IsCollisionOBBPlane(const BoundingBoxOBB& obb, const CollisionPlane& plane)
{
    Vector3 normal = GetPlaneNormal(plane);
    float radius = ProjectOBB(obb, normal);
    float distance = std::abs(SignedDistancePointPlane(obb.WorldCenter, plane));
    return distance <= radius;
}

bool IsCollisionCapsulePlane(const BoundingCapsule& capsule, const CollisionPlane& plane)
{
    float d0 = SignedDistancePointPlane(capsule.StartPoint, plane);
    float d1 = SignedDistancePointPlane(capsule.EndPoint, plane);

    float minDistance = std::min(d0, d1) - capsule.Radius;
    float maxDistance = std::max(d0, d1) + capsule.Radius;

    return minDistance <= 0.0f && maxDistance >= 0.0f;
}

// ===== 線分との交差（射線・視線） =====

bool CollisionSegmentSphere(const Segment& segment, const CollisionBoundingSphere& sphere, float* hitT)
{
    const Vector3 offset = segment.StartPoint - sphere.Center;
    const Vector3 direction = segment.EndPoint - segment.StartPoint;
    const float c = offset.LengthSquared() - sphere.Radius * sphere.Radius;
    if (c <= 0.0f)
    {
        if (hitT)
        {
            *hitT = 0.0f;
        }
        return true;
    }
    const float a = direction.LengthSquared();
    if (a <= kEpsilon * kEpsilon) return false;

    const float b = offset.Dot(direction);
    const float discriminant = b * b - a * c;
    if (discriminant < 0.0f) return false;

    const float t = (-b - std::sqrt(discriminant)) / a;
    if (t < 0.0f || t > 1.0f) return false;

    if (hitT)
    {
        *hitT = t;
    }
    return true;
}

bool CollisionSegmentCapsule(const Segment& segment, const BoundingCapsule& capsule, float* hitT)
{
    Vector3 nearest{};
    float nearestT = 0.0f;
    if (CalcPointSegmentDist(segment.StartPoint, {capsule.StartPoint, capsule.EndPoint}, nearest, nearestT) <= capsule.Radius)
    {
        if (hitT)
        {
            *hitT = 0.0f;
        }
        return true;
    }
    float firstT = std::numeric_limits<float>::max();
    float t = 0.0f;
    if (CollisionSegmentSphere(segment, {capsule.StartPoint, capsule.Radius}, &t))
    {
        firstT = t;
    }
    if (CollisionSegmentSphere(segment, {capsule.EndPoint, capsule.Radius}, &t))
    {
        firstT = std::min(firstT, t);
    }
    Vector3 axis = capsule.EndPoint - capsule.StartPoint;
    const float length = axis.Length();
    if (length > kEpsilon)
    {
        axis /= length;
        const Vector3 direction = segment.EndPoint - segment.StartPoint;
        const Vector3 offset = segment.StartPoint - capsule.StartPoint;
        const float along = offset.Dot(axis);
        const float deltaAlong = direction.Dot(axis);
        const Vector3 radial = offset - axis * along;
        const Vector3 deltaRadial = direction - axis * deltaAlong;
        const float a = deltaRadial.LengthSquared();
        const float b = radial.Dot(deltaRadial);
        const float c = radial.LengthSquared() - capsule.Radius * capsule.Radius;
        const float discriminant = b * b - a * c;
        if (a > kEpsilon * kEpsilon && discriminant >= 0.0f)
        {
            const float roots[]{(-b - std::sqrt(discriminant)) / a, (-b + std::sqrt(discriminant)) / a};
            for (float root : roots)
            {
                const float height = along + deltaAlong * root;
                if (root >= 0.0f && root <= 1.0f && height >= 0.0f && height <= length)
                {
                    firstT = std::min(firstT, root);
                }
            }
        }
    }
    if (firstT > 1.0f) return false;

    if (hitT)
    {
        *hitT = firstT;
    }
    return true;
}

bool CollisionSegmentAABB(const Segment& segment, const BoundingBoxAABB& aabb, float* hitT)
{
    Vector3 direction = segment.EndPoint - segment.StartPoint;
    float tMin = 0.0f;
    float tMax = 1.0f;

    if (!IntersectSlab(segment.StartPoint.x, direction.x, aabb.Min.x, aabb.Max.x, tMin, tMax))
    {
        return false;
    }
    if (!IntersectSlab(segment.StartPoint.y, direction.y, aabb.Min.y, aabb.Max.y, tMin, tMax))
    {
        return false;
    }
    if (!IntersectSlab(segment.StartPoint.z, direction.z, aabb.Min.z, aabb.Max.z, tMin, tMax))
    {
        return false;
    }

    if (hitT != nullptr)
    {
        *hitT = tMin;
    }

    return true;
}

bool CollisionSegmentOBB(const Segment& segment, const BoundingBoxOBB& obb, float* hitT)
{
    const Vector3 direction = segment.EndPoint - segment.StartPoint;
    const Vector3 startOffset = segment.StartPoint - obb.WorldCenter;
    const Vector3 axes[3] = {obb.AxisX, obb.AxisY, obb.AxisZ};
    const float halfExtents[3] = {
        obb.LengthX * 0.5f,
        obb.LengthY * 0.5f,
        obb.LengthZ * 0.5f,
    };
    float tMin = 0.0f;
    float tMax = 1.0f;
    for (int axis = 0; axis < 3; ++axis)
    {
        if (!IntersectSlab(
            startOffset.Dot(axes[axis]),
            direction.Dot(axes[axis]),
            -halfExtents[axis],
            halfExtents[axis],
            tMin,
            tMax))
        {
            return false;
        }
    }

    if (hitT != nullptr)
    {
        *hitT = tMin;
    }
    return true;
}

bool CollisionSegmentCylinder(const Segment& segment, const BoundingCylinder& cylinder, float* hitT)
{
    const Vector3 direction = segment.EndPoint - segment.StartPoint;
    const Vector3 start = segment.StartPoint - cylinder.Center;
    const float halfHeight = cylinder.Height * 0.5f;
    const float radiusSquared = cylinder.Radius * cylinder.Radius;
    float bestT = std::numeric_limits<float>::max();

    if (start.x * start.x + start.z * start.z <= radiusSquared + kEpsilon && start.y >= -halfHeight - kEpsilon &&
        start.y <= halfHeight + kEpsilon)
    {
        bestT = 0.0f;
    }

    const float a = direction.x * direction.x + direction.z * direction.z;
    if (a > kEpsilon)
    {
        const float b = 2.0f * (start.x * direction.x + start.z * direction.z);
        const float c = start.x * start.x + start.z * start.z - radiusSquared;
        const float discriminant = b * b - 4.0f * a * c;
        if (discriminant >= 0.0f)
        {
            const float root = std::sqrt(discriminant);
            const float candidates[2] = {
                (-b - root) / (2.0f * a),
                (-b + root) / (2.0f * a),
            };
            for (float candidate : candidates)
            {
                if (candidate < 0.0f || candidate > 1.0f || candidate >= bestT)
                {
                    continue;
                }
                const float y = start.y + direction.y * candidate;
                if (y >= -halfHeight - kEpsilon && y <= halfHeight + kEpsilon)
                {
                    bestT = candidate;
                }
            }
        }
    }

    if (std::abs(direction.y) > kEpsilon)
    {
        const float capY[2] = {-halfHeight, halfHeight};
        for (float y : capY)
        {
            const float candidate = (y - start.y) / direction.y;
            if (candidate < 0.0f || candidate > 1.0f || candidate >= bestT)
            {
                continue;
            }
            const float x = start.x + direction.x * candidate;
            const float z = start.z + direction.z * candidate;
            if (x * x + z * z <= radiusSquared + kEpsilon)
            {
                bestT = candidate;
            }
        }
    }

    if (bestT == std::numeric_limits<float>::max())
    {
        return false;
    }
    if (hitT != nullptr)
    {
        *hitT = bestT;
    }
    return true;
}

bool CollisionSegmentRamp(const Segment& segment, const RampCollider& ramp, float* hitT)
{
    float enterT = 0.0f;
    float exitT = 1.0f;
    for (const CollisionPlane& plane : ramp.Planes)
    {
        const float startDistance = SignedDistanceToPlane(segment.StartPoint, plane);
        const float endDistance = SignedDistanceToPlane(segment.EndPoint, plane);
        if (startDistance > kEpsilon && endDistance > kEpsilon)
        {
            return false;
        }
        if (startDistance <= kEpsilon && endDistance <= kEpsilon)
        {
            continue;
        }

        const float denominator = startDistance - endDistance;
        if (std::abs(denominator) <= kEpsilon)
        {
            continue;
        }
        const float planeT = startDistance / denominator;
        if (startDistance > endDistance)
        {
            enterT = std::max(enterT, planeT);
        }
        else
        {
            exitT = std::min(exitT, planeT);
        }
        if (enterT > exitT)
        {
            // 軒先では底面と斜面の交点が丸め誤差で前後する。許容幅は線分の長さに依存させない。
            constexpr float kEdgeTolerance = 1.0e-5f;
            const float gap = (enterT - exitT) * (segment.EndPoint - segment.StartPoint).Length();
            if (gap > kEdgeTolerance) return false;
        }
    }

    if (hitT != nullptr)
    {
        *hitT = enterT;
    }
    return true;
}

bool CollisionSegmentQuad(const Segment& segment, const Vector3 corners[4], float* hitT, Vector3* hitPoint)
{
    Vector3 normal = (corners[1] - corners[0]).Cross(corners[2] - corners[0]);
    if (normal.LengthSquared() <= kEpsilon * kEpsilon)
    {
        return false;
    }
    normal.Normalize();

    Vector3 point = Vector3::Zero;
    float t = 0.0f;
    if (!CollisionSegmentPlane(segment, {corners[0], normal}, &point, &t))
    {
        return false;
    }
    if (!IsPointInTriangle(point, corners[0], corners[1], corners[2]) &&
        !IsPointInTriangle(point, corners[0], corners[2], corners[3]))
    {
        return false;
    }

    if (hitT != nullptr)
    {
        *hitT = t;
    }
    if (hitPoint != nullptr)
    {
        *hitPoint = point;
    }
    return true;
}

bool CollisionSegmentPlane(const Segment& segment, const CollisionPlane& plane, Vector3* hitPoint, float* hitT)
{
    Vector3 normal = GetPlaneNormal(plane);
    Vector3 direction = segment.EndPoint - segment.StartPoint;
    float denom = direction.Dot(normal);

    if (std::abs(denom) <= kEpsilon)
    {
        float dist = SignedDistancePointPlane(segment.StartPoint, plane);
        if (std::abs(dist) <= kEpsilon)
        {
            if (hitPoint != nullptr)
            {
                *hitPoint = segment.StartPoint;
            }
            if (hitT != nullptr)
            {
                *hitT = 0.0f;
            }
            return true;
        }
        return false;
    }

    float t = (plane.Point - segment.StartPoint).Dot(normal) / denom;
    if (t < 0.0f || t > 1.0f)
    {
        return false;
    }

    if (hitPoint != nullptr)
    {
        *hitPoint = segment.StartPoint + direction * t;
    }
    if (hitT != nullptr)
    {
        *hitT = t;
    }

    return true;
}

// ===== カプセルの接触（押し出し方向つき） =====

bool GetCapsuleOBBContact(const BoundingCapsule& capsule, const BoundingBoxOBB& obb, CollisionContact& outContact)
{
    outContact = {};

    const Vector3 localAxis[3] = {obb.AxisX, obb.AxisY, obb.AxisZ};
    const float halfExtent[3] = {
        obb.LengthX * 0.5f,
        obb.LengthY * 0.5f,
        obb.LengthZ * 0.5f,
    };

    const Vector3 localStart = ToObbLocal(obb, capsule.StartPoint);
    const Vector3 localEnd = ToObbLocal(obb, capsule.EndPoint);
    const Vector3 direction = localEnd - localStart;

    const float expandedExtent[3] = {
        halfExtent[0] + capsule.Radius,
        halfExtent[1] + capsule.Radius,
        halfExtent[2] + capsule.Radius,
    };

    float enterT = 0.0f;
    float exitT = 1.0f;
    for (int axis = 0; axis < 3; ++axis)
    {
        const float start = (&localStart.x)[axis];
        const float delta = (&direction.x)[axis];
        const float minValue = -expandedExtent[axis];
        const float maxValue = expandedExtent[axis];
        if (!IntersectSlab(start, delta, minValue, maxValue, enterT, exitT))
        {
            return false;
        }
    }

    // 中心線のうち、半径分だけ拡張した OBB 内にある区間全体を外へ出せる、最も近い面を押し出しに使う。
    // 入口の一点だけで量ると、せり出した壁に上半身だけが入った時に深さが 0 になり、押し戻せない。
    const Vector3 localEnter = localStart + direction * enterT;
    const Vector3 localExit = localStart + direction * exitT;
    float smallestClearance = std::numeric_limits<float>::max();
    int bestAxis = 0;
    float bestSign = 1.0f;

    for (int axis = 0; axis < 3; ++axis)
    {
        const float enterValue = (&localEnter.x)[axis];
        const float exitValue = (&localExit.x)[axis];
        const float positiveClearance = expandedExtent[axis] - std::min(enterValue, exitValue);
        const float negativeClearance = expandedExtent[axis] + std::max(enterValue, exitValue);
        if (positiveClearance < smallestClearance)
        {
            smallestClearance = positiveClearance;
            bestAxis = axis;
            bestSign = 1.0f;
        }
        if (negativeClearance < smallestClearance)
        {
            smallestClearance = negativeClearance;
            bestAxis = axis;
            bestSign = -1.0f;
        }
    }

    outContact.Normal = localAxis[bestAxis] * bestSign;
    outContact.PenetrationDepth = std::max(smallestClearance, 0.0f);
    return true;
}

bool GetSweptCapsuleOBBEntryContact(
    const BoundingCapsule& capsule,
    const Vector3& displacement,
    const BoundingBoxOBB& obb,
    CollisionContact& outContact)
{
    outContact = {};
    const Vector3 axes[3] = {obb.AxisX, obb.AxisY, obb.AxisZ};
    const float halfExtents[3] = {
        obb.LengthX * 0.5f + capsule.Radius,
        obb.LengthY * 0.5f + capsule.Radius,
        obb.LengthZ * 0.5f + capsule.Radius,
    };
    const Vector3 startOffset = capsule.StartPoint - obb.WorldCenter;
    const Vector3 endOffset = capsule.EndPoint - obb.WorldCenter;
    float enterT = 0.0f;
    float exitT = 1.0f;
    int enterAxis = -1;
    float enterSign = 0.0f;

    for (int axis = 0; axis < 3; ++axis)
    {
        const float startA = startOffset.Dot(axes[axis]);
        const float startB = endOffset.Dot(axes[axis]);
        const float intervalMin = std::min(startA, startB);
        const float intervalMax = std::max(startA, startB);
        const float delta = displacement.Dot(axes[axis]);
        const float extent = halfExtents[axis];
        if (std::abs(delta) <= kEpsilon)
        {
            if (intervalMax < -extent || intervalMin > extent)
            {
                return false;
            }
            continue;
        }

        const float t0 = (-extent - intervalMax) / delta;
        const float t1 = (extent - intervalMin) / delta;
        const float axisEnterT = std::min(t0, t1);
        const float axisExitT = std::max(t0, t1);
        if (axisEnterT > enterT)
        {
            enterT = axisEnterT;
            enterAxis = axis;
            enterSign = (delta > 0.0f) ? -1.0f : 1.0f;
        }
        exitT = std::min(exitT, axisExitT);
        if (enterT > exitT || enterT > 1.0f)
        {
            return false;
        }
    }

    if (enterAxis < 0 || enterT < 0.0f)
    {
        return false;
    }
    outContact.Normal = axes[enterAxis] * enterSign;
    return true;
}

bool GetCapsuleCylinderContact(
    const BoundingCapsule& capsule,
    const BoundingCylinder& cylinder,
    CollisionContact& outContact)
{
    outContact = {};

    const float segmentMinY = std::min(capsule.StartPoint.y, capsule.EndPoint.y);
    const float segmentMaxY = std::max(capsule.StartPoint.y, capsule.EndPoint.y);
    const float expandedBottom = cylinder.Center.y - cylinder.Height * 0.5f - capsule.Radius;
    const float expandedTop = cylinder.Center.y + cylinder.Height * 0.5f + capsule.Radius;
    if (segmentMaxY < expandedBottom || segmentMinY > expandedTop)
    {
        return false;
    }

    const Vector3 capsuleCenter = (capsule.StartPoint + capsule.EndPoint) * 0.5f;
    const float deltaX = capsuleCenter.x - cylinder.Center.x;
    const float deltaZ = capsuleCenter.z - cylinder.Center.z;
    const float horizontalDistanceSq = deltaX * deltaX + deltaZ * deltaZ;
    const float expandedRadius = cylinder.Radius + capsule.Radius;
    if (horizontalDistanceSq > expandedRadius * expandedRadius)
    {
        return false;
    }

    const float horizontalDistance = std::sqrt(horizontalDistanceSq);
    const float sideDepth = expandedRadius - horizontalDistance;
    const float topDepth = expandedTop - segmentMinY;
    const float bottomDepth = segmentMaxY - expandedBottom;

    outContact.Normal = (horizontalDistance > kEpsilon)
                            ? Vector3(deltaX / horizontalDistance, 0.0f, deltaZ / horizontalDistance)
                            : Vector3(1.0f, 0.0f, 0.0f);
    outContact.PenetrationDepth = sideDepth;
    if (topDepth < outContact.PenetrationDepth)
    {
        outContact.Normal = Vector3::Up;
        outContact.PenetrationDepth = topDepth;
    }
    if (bottomDepth < outContact.PenetrationDepth)
    {
        outContact.Normal = Vector3::Down;
        outContact.PenetrationDepth = bottomDepth;
    }

    outContact.PenetrationDepth = std::max(outContact.PenetrationDepth, 0.0f);
    return true;
}

bool GetSweptCapsuleCylinderEntryContact(
    const BoundingCapsule& capsule,
    const Vector3& displacement,
    const BoundingCylinder& cylinder,
    CollisionContact& outContact)
{
    outContact = {};

    const float segmentMinY = std::min(capsule.StartPoint.y, capsule.EndPoint.y);
    const float segmentMaxY = std::max(capsule.StartPoint.y, capsule.EndPoint.y);
    const float expandedBottom = cylinder.Center.y - cylinder.Height * 0.5f - capsule.Radius;
    const float expandedTop = cylinder.Center.y + cylinder.Height * 0.5f + capsule.Radius;
    if (segmentMaxY < expandedBottom || segmentMinY > expandedTop)
    {
        return false;
    }

    const Vector3 capsuleCenter = (capsule.StartPoint + capsule.EndPoint) * 0.5f;
    const float startX = capsuleCenter.x - cylinder.Center.x;
    const float startZ = capsuleCenter.z - cylinder.Center.z;
    const float expandedRadius = cylinder.Radius + capsule.Radius;
    if (startX * startX + startZ * startZ <= expandedRadius * expandedRadius)
    {
        return GetCapsuleCylinderContact(capsule, cylinder, outContact);
    }

    const float a = displacement.x * displacement.x + displacement.z * displacement.z;
    if (a <= kEpsilon * kEpsilon)
    {
        return false;
    }

    const float b = 2.0f * (startX * displacement.x + startZ * displacement.z);
    const float c = startX * startX + startZ * startZ - expandedRadius * expandedRadius;
    const float discriminant = b * b - 4.0f * a * c;
    if (discriminant < 0.0f)
    {
        return false;
    }

    const float enterT = (-b - std::sqrt(discriminant)) / (2.0f * a);
    if (enterT < 0.0f || enterT > 1.0f)
    {
        return false;
    }

    Vector3 normal(startX + displacement.x * enterT, 0.0f, startZ + displacement.z * enterT);
    normal.Normalize();
    outContact.Normal = normal;
    return true;
}

bool GetCapsuleRampContact(
    const BoundingCapsule& capsule,
    const RampCollider& ramp,
    CollisionContact& outContact,
    float minFaceNormalY,
    float maxFaceNormalY)
{
    outContact = {};

    CollisionContact broadPhaseContact{};
    if (!GetCapsuleOBBContact(capsule, ramp.BroadPhaseBounds, broadPhaseContact))
    {
        return false;
    }

    const Segment centerLine{capsule.StartPoint, capsule.EndPoint};
    if (CollisionSegmentRamp(centerLine, ramp))
    {
        float smallestExitDepth = std::numeric_limits<float>::max();
        for (std::size_t planeIndex = 0; planeIndex < ramp.Planes.size(); ++planeIndex)
        {
            if (!IsRampFaceAllowed(ramp, planeIndex, minFaceNormalY, maxFaceNormalY))
            {
                continue;
            }

            const CollisionPlane& plane = ramp.Planes[planeIndex];
            const float minCenterDistance = std::min(
                SignedDistanceToPlane(capsule.StartPoint, plane),
                SignedDistanceToPlane(capsule.EndPoint, plane));
            const float exitDepth = capsule.Radius - minCenterDistance;
            if (exitDepth < smallestExitDepth)
            {
                smallestExitDepth = exitDepth;
                outContact.Normal = plane.Normal;
            }
        }
        if (smallestExitDepth == std::numeric_limits<float>::max())
        {
            return false;
        }

        outContact.PenetrationDepth = std::max(smallestExitDepth, 0.0f);
        return outContact.Normal.LengthSquared() > kEpsilon * kEpsilon;
    }

    struct FaceTriangle
    {
        std::size_t Indices[3];
        std::size_t PlaneIndex;
    };
    constexpr FaceTriangle faceTriangles[] = {
        {{0, 1, 5}, 0}, {{0, 5, 4}, 0}, {{3, 7, 6}, 1}, {{3, 6, 2}, 1}, {{4, 5, 6}, 2}, {{4, 6, 7}, 2},
        {{0, 3, 2}, 3}, {{0, 2, 1}, 3}, {{0, 4, 7}, 4}, {{0, 7, 3}, 4}, {{1, 2, 6}, 5}, {{1, 6, 5}, 5},
    };

    float closestDistanceSq = std::numeric_limits<float>::max();
    Vector3 closestCapsulePoint = Vector3::Zero;
    Vector3 closestRampPoint = Vector3::Zero;
    std::size_t closestPlaneIndex = 0;
    for (const FaceTriangle& triangle : faceTriangles)
    {
        if (!IsRampFaceAllowed(ramp, triangle.PlaneIndex, minFaceNormalY, maxFaceNormalY))
        {
            continue;
        }

        const Vector3& a = ramp.Vertices[triangle.Indices[0]];
        const Vector3& b = ramp.Vertices[triangle.Indices[1]];
        const Vector3& c = ramp.Vertices[triangle.Indices[2]];
        // 四角錐の頂点でつぶれた三角形は最近点の計算から外す。
        if (a == b || b == c || c == a)
        {
            continue;
        }
        Vector3 capsulePoint = Vector3::Zero;
        Vector3 rampPoint = Vector3::Zero;
        const float distanceSq = SqDistSegmentTriangle(centerLine, a, b, c, capsulePoint, rampPoint);
        if (distanceSq < closestDistanceSq)
        {
            closestDistanceSq = distanceSq;
            closestCapsulePoint = capsulePoint;
            closestRampPoint = rampPoint;
            closestPlaneIndex = triangle.PlaneIndex;
        }
    }

    const float radiusSq = capsule.Radius * capsule.Radius;
    if (closestDistanceSq >= radiusSq)
    {
        return false;
    }

    const float closestDistance = std::sqrt(std::max(closestDistanceSq, 0.0f));
    outContact.Normal = (closestDistance > kEpsilon) ? (closestCapsulePoint - closestRampPoint) / closestDistance
                                                   : ramp.Planes[closestPlaneIndex].Normal;
    outContact.PenetrationDepth = capsule.Radius - closestDistance;
    return true;
}

bool GetSweptCapsuleRampEntryContact(
    const BoundingCapsule& capsule,
    const Vector3& displacement,
    const RampCollider& ramp,
    CollisionContact& outContact,
    float minFaceNormalY,
    float maxFaceNormalY)
{
    outContact = {};
    if (GetCapsuleRampContact(capsule, ramp, outContact, minFaceNormalY, maxFaceNormalY))
    {
        return true;
    }

    const float travelDistance = displacement.Length();
    if (travelDistance <= kEpsilon)
    {
        return false;
    }

    // 固定距離のサンプルで区間を求め、二分探索で最初の重なりへ近づける。
    const float maxSampleDistance = std::clamp(capsule.Radius * 0.25f, 0.01f, 0.05f);
    const int sampleCount = std::clamp(static_cast<int>(std::ceil(travelDistance / maxSampleDistance)), 1, 256);
    float clearT = 0.0f;
    for (int sampleIndex = 1; sampleIndex <= sampleCount; ++sampleIndex)
    {
        const float sampleT = static_cast<float>(sampleIndex) / static_cast<float>(sampleCount);
        const BoundingCapsule sampleCapsule = TranslateCapsule(capsule, displacement * sampleT);
        CollisionContact sampleContact{};
        if (!GetCapsuleRampContact(sampleCapsule, ramp, sampleContact, minFaceNormalY, maxFaceNormalY))
        {
            clearT = sampleT;
            continue;
        }

        float hitT = sampleT;
        for (int iteration = 0; iteration < 10; ++iteration)
        {
            const float midT = (clearT + hitT) * 0.5f;
            const BoundingCapsule midCapsule = TranslateCapsule(capsule, displacement * midT);
            CollisionContact midContact{};
            if (GetCapsuleRampContact(midCapsule, ramp, midContact, minFaceNormalY, maxFaceNormalY))
            {
                hitT = midT;
                sampleContact = midContact;
            }
            else
            {
                clearT = midT;
            }
        }

        outContact = sampleContact;
        return true;
    }
    return false;
}
