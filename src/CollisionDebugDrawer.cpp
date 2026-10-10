#include "CollisionDebugDrawer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <imgui.h>
#include "Camera.h"
#include "GameObjectCollection.h"

namespace
{
    constexpr int kCircleSegments = 24;
    constexpr int kCapSegments = 6;
    constexpr float kEpsilon = 1.0e-6f;

    bool IsFinite(const Vector3& point)
    {
        return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
    }

    void AddLine(std::vector<CollisionDebugLine>& lines, const Vector3& start, const Vector3& end)
    {
        if (IsFinite(start) && IsFinite(end)) lines.push_back({start, end});
    }

    void AddRing(std::vector<CollisionDebugLine>& lines, const Vector3& center,
                 const Vector3& axisX, const Vector3& axisY, float radius)
    {
        if (!std::isfinite(radius) || radius <= 0.0f) return;
        for (int i = 0; i < kCircleSegments; ++i)
        {
            const float a = DirectX::XM_2PI * static_cast<float>(i) / kCircleSegments;
            const float b = DirectX::XM_2PI * static_cast<float>(i + 1) / kCircleSegments;
            AddLine(lines, center + radius * (axisX * std::cos(a) + axisY * std::sin(a)),
                           center + radius * (axisX * std::cos(b) + axisY * std::sin(b)));
        }
    }

    void AddSphere(std::vector<CollisionDebugLine>& lines, const Vector3& center, float radius)
    {
        AddRing(lines, center, Vector3::UnitX, Vector3::UnitY, radius);
        AddRing(lines, center, Vector3::UnitY, Vector3::UnitZ, radius);
        AddRing(lines, center, Vector3::UnitZ, Vector3::UnitX, radius);
    }

    void AddBox(std::vector<CollisionDebugLine>& lines, const Vector3& center,
                const Vector3& halfX, const Vector3& halfY, const Vector3& halfZ)
    {
        std::array<Vector3, 8> corners;
        for (unsigned int i = 0; i < corners.size(); ++i)
            corners[i] = center + ((i & 1) ? halfX : -halfX) +
                                  ((i & 2) ? halfY : -halfY) + ((i & 4) ? halfZ : -halfZ);
        for (unsigned int i = 0; i < corners.size(); ++i)
            for (unsigned int axis : {1u, 2u, 4u})
                if (i < (i ^ axis)) AddLine(lines, corners[i], corners[i ^ axis]);
    }

    void GetPlaneAxes(Vector3 normal, Vector3& axisX, Vector3& axisY)
    {
        normal.Normalize();
        const Vector3 reference = std::abs(normal.y) < 0.9f ? Vector3::UnitY : Vector3::UnitX;
        axisX = normal.Cross(reference);
        axisX.Normalize();
        axisY = normal.Cross(axisX);
    }

    void AddCapsule(std::vector<CollisionDebugLine>& lines, const BoundingCapsule& capsule)
    {
        if (!IsFinite(capsule.StartPoint) || !IsFinite(capsule.EndPoint) ||
            !std::isfinite(capsule.Radius) || capsule.Radius <= 0.0f) return;
        Vector3 axis = capsule.EndPoint - capsule.StartPoint;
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
            AddLine(lines, capsule.StartPoint + radial * capsule.Radius,
                           capsule.EndPoint + radial * capsule.Radius);
            for (int part = 0; part < kCapSegments; ++part)
            {
                const float a = DirectX::XM_PIDIV2 * static_cast<float>(part) / kCapSegments;
                const float b = DirectX::XM_PIDIV2 * static_cast<float>(part + 1) / kCapSegments;
                for (int end = 0; end < 2; ++end)
                {
                    const Vector3 center = end ? capsule.EndPoint : capsule.StartPoint;
                    const Vector3 outward = end ? axis : -axis;
                    AddLine(lines, center + capsule.Radius * (radial * std::cos(a) + outward * std::sin(a)),
                                   center + capsule.Radius * (radial * std::cos(b) + outward * std::sin(b)));
                }
            }
        }
    }
}

std::vector<CollisionDebugLine> CollisionDebugDrawer::BuildLines(const Collider& collider)
{
    std::vector<CollisionDebugLine> lines;
    if (!collider.Enabled) return lines;
    switch (collider.type)
    {
    case ColliderType::None: break;
    case ColliderType::Segment:
        AddLine(lines, collider.segment.StartPoint, collider.segment.EndPoint);
        break;
    case ColliderType::Plane:
    {
        // 無限平面の表示だけ有限サイズに切り取る。衝突範囲は変更しない。
        const auto& plane = collider.plane;
        if (!IsFinite(plane.Normal) || plane.Normal.LengthSquared() < kEpsilon ||
            !std::isfinite(collider.planeSize) || collider.planeSize <= 0.0f) break;
        Vector3 x, y;
        GetPlaneAxes(plane.Normal, x, y);
        x *= collider.planeSize * 0.5f;
        y *= collider.planeSize * 0.5f;
        const std::array<Vector3, 4> corners{plane.Point - x - y, plane.Point + x - y,
                                            plane.Point + x + y, plane.Point - x + y};
        for (std::size_t i = 0; i < corners.size(); ++i)
            AddLine(lines, corners[i], corners[(i + 1) % corners.size()]);
        break;
    }
    case ColliderType::Sphere:
        AddSphere(lines, collider.sphere.Center, collider.sphere.Radius);
        break;
    case ColliderType::Capsule:
        AddCapsule(lines, collider.capsule);
        break;
    case ColliderType::Cylinder:
    {
        const auto& cylinder = collider.cylinder;
        if (!std::isfinite(cylinder.Height) || cylinder.Height <= 0.0f ||
            !std::isfinite(cylinder.Radius) || cylinder.Radius <= 0.0f) break;
        const Vector3 top = cylinder.Center + Vector3::UnitY * cylinder.Height * 0.5f;
        const Vector3 bottom = cylinder.Center - Vector3::UnitY * cylinder.Height * 0.5f;
        AddRing(lines, top, Vector3::UnitX, Vector3::UnitZ, cylinder.Radius);
        AddRing(lines, bottom, Vector3::UnitX, Vector3::UnitZ, cylinder.Radius);
        for (const auto& direction : {Vector3::UnitX, -Vector3::UnitX, Vector3::UnitZ, -Vector3::UnitZ})
            AddLine(lines, top + direction * cylinder.Radius, bottom + direction * cylinder.Radius);
        break;
    }
    case ColliderType::AABB:
    {
        const Vector3 size = collider.aabb.Max - collider.aabb.Min;
        if (size.x <= 0.0f || size.y <= 0.0f || size.z <= 0.0f) break;
        AddBox(lines, (collider.aabb.Min + collider.aabb.Max) * 0.5f,
               Vector3::UnitX * size.x * 0.5f, Vector3::UnitY * size.y * 0.5f,
               Vector3::UnitZ * size.z * 0.5f);
        break;
    }
    case ColliderType::OBB:
    {
        const auto& box = collider.obb;
        if (box.LengthX <= 0.0f || box.LengthY <= 0.0f || box.LengthZ <= 0.0f) break;
        AddBox(lines, box.WorldCenter, box.AxisX * box.LengthX * 0.5f,
               box.AxisY * box.LengthY * 0.5f, box.AxisZ * box.LengthZ * 0.5f);
        break;
    }
    case ColliderType::Ramp:
    {
        constexpr std::size_t edges[12][2] = {
            {0,1}, {1,2}, {2,3}, {3,0}, {4,5}, {5,6}, {6,7}, {7,4}, {0,4}, {1,5}, {2,6}, {3,7}};
        for (const auto& edge : edges)
            AddLine(lines, collider.ramp.Vertices[edge[0]], collider.ramp.Vertices[edge[1]]);
        break;
    }
    case ColliderType::Quad:
        for (std::size_t i = 0; i < collider.quad.Corners.size(); ++i)
            AddLine(lines, collider.quad.Corners[i], collider.quad.Corners[(i + 1) % 4]);
        break;
    }
    return lines;
}

bool CollisionDebugDrawer::ProjectLine(const CollisionDebugLine& line, const Matrix& viewProjection,
                                       float width, float height,
                                       DirectX::SimpleMath::Vector2& start, DirectX::SimpleMath::Vector2& end)
{
    using DirectX::SimpleMath::Vector4;
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0f || height <= 0.0f) return false;
    Vector4 a = Vector4::Transform(Vector4(line.Start.x, line.Start.y, line.Start.z, 1.0f), viewProjection);
    Vector4 b = Vector4::Transform(Vector4(line.End.x, line.End.y, line.End.z, 1.0f), viewProjection);
    const auto finite = [](const Vector4& point)
    { return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z) && std::isfinite(point.w); };
    if (!finite(a) || !finite(b)) return false;
    // 除算前に視錐台の六面で切り取り、背後や近距離の線が画面全体へ飛ぶのを防ぐ。
    float enter = 0.0f, leave = 1.0f;
    const std::array<float, 6> distanceA{a.x+a.w, a.w-a.x, a.y+a.w, a.w-a.y, a.z, a.w-a.z};
    const std::array<float, 6> distanceB{b.x+b.w, b.w-b.x, b.y+b.w, b.w-b.y, b.z, b.w-b.z};
    for (std::size_t i = 0; i < distanceA.size(); ++i)
    {
        if (distanceA[i] < 0.0f && distanceB[i] < 0.0f) return false;
        if (distanceA[i] < 0.0f || distanceB[i] < 0.0f)
        {
            const float t = distanceA[i] / (distanceA[i] - distanceB[i]);
            if (distanceA[i] < 0.0f) enter = std::max(enter, t);
            else leave = std::min(leave, t);
        }
    }
    if (enter > leave) return false;
    const Vector4 delta = b - a;
    b = a + delta * leave;
    a += delta * enter;
    if (a.w <= kEpsilon || b.w <= kEpsilon) return false;
    start = {(a.x/a.w + 1.0f) * width * 0.5f, (1.0f - a.y/a.w) * height * 0.5f};
    end = {(b.x/b.w + 1.0f) * width * 0.5f, (1.0f - b.y/b.w) * height * 0.5f};
    return true;
}

void CollisionDebugDrawer::Draw(const GameObjectCollection& objects, const Camera& camera,
                                float width, float height)
{
    if (!ImGui::GetCurrentContext() || width <= 0.0f || height <= 0.0f) return;
    const Matrix viewProjection = camera.GetViewMatrix() * camera.GetProjectionMatrix(width / height);
    auto* drawList = ImGui::GetBackgroundDrawList();
    const ImVec2 origin = ImGui::GetMainViewport()->Pos;
    for (const auto& object : objects.GetObjects())
    {
        if (!object->IsActive()) continue;
        for (const auto& collider : object->GetColliders())
        {
            const ImU32 color = collider.IsTrigger() ? IM_COL32(255, 220, 0, 255) : IM_COL32(0, 255, 100, 255);
            for (const auto& line : BuildLines(collider))
            {
                DirectX::SimpleMath::Vector2 start, end;
                if (ProjectLine(line, viewProjection, width, height, start, end))
                    drawList->AddLine(ImVec2(origin.x + start.x, origin.y + start.y),
                                      ImVec2(origin.x + end.x, origin.y + end.y), color, 1.5f);
            }
        }
    }
}
