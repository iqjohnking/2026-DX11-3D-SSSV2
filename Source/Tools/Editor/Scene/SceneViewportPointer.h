#pragma once

#include <optional>
#include "Tools/Debug/Gizmos/CollisionDebugDrawer.h"

// 編集用のマウス座標をワールド座標に変換する。
struct SceneViewportPointer
{
    Segment Ray;
    DirectX::SimpleMath::Vector2 Cursor;
    Matrix ViewProjection;
    float Width;
    float Height;

    bool IsNear(const Vector3& point, float radius) const
    {
        const std::optional<float> distance = GetScreenDistanceSquared(point);
        return distance && *distance <= radius * radius;
    }

    std::optional<float> GetScreenDistanceSquared(const Vector3& point) const
    {
        DirectX::SimpleMath::Vector2 screen;
        DirectX::SimpleMath::Vector2 unused;
        if (!CollisionDebugDrawer::ProjectLine({point, point}, ViewProjection, Width, Height, screen, unused))
        {
            return std::nullopt;
        }
        return (screen - Cursor).LengthSquared();
    }

    std::optional<Vector3> GetPlanePoint(float height) const
    {
        Vector3 point;
        const CollisionPlane plane{{0.0f, height, 0.0f}, Vector3::Up};
        if (!CollisionSegmentPlane(Ray, plane, &point)) return std::nullopt;
        return point;
    }

    // 視線と軸の最近接点を求める。ほぼ平行なら操作できない。
    std::optional<float> GetAxisDistance(const Vector3& origin, const Vector3& axis) const
    {
        Vector3 direction = Ray.EndPoint - Ray.StartPoint;
        direction.Normalize();
        const float alignment = direction.Dot(axis);
        const float denominator = 1.0f - alignment * alignment;
        if (denominator < 0.01f) return std::nullopt;

        const Vector3 offset = Ray.StartPoint - origin;
        return (offset.Dot(axis) - alignment * offset.Dot(direction)) / denominator;
    }
};
