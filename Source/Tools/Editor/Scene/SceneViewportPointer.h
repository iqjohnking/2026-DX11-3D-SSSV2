#pragma once

#include <cmath>
#include <optional>
#include "Tools/Debug/Gizmos/CollisionDebugDrawer.h"

/// 編集用カーソルの画面座標、ワールドの視線、投影情報を持つ。平面・軸の操作や画面上の距離計算に使う。
struct SceneViewportPointer
{
    Segment Ray;
    DirectX::SimpleMath::Vector2 Cursor;
    Matrix ViewProjection;
    float Width;
    float Height;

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
        return GetPlanePoint({{0.0f, height, 0.0f}, Vector3::Up});
    }

    std::optional<Vector3> GetPlanePoint(const CollisionPlane& plane) const
    {
        Vector3 point;
        if (!CollisionSegmentPlane(Ray, plane, &point)) return std::nullopt;
        return point;
    }

    /// 軸の最近接点のうち、視線の区間内の深度にある点を返す。平行に近い場合や奥行きの範囲外は nullopt。
    std::optional<Vector3> GetAxisPointInView(const Vector3& origin, const Vector3& axis) const
    {
        const std::optional<float> distance = GetAxisDistance(origin, axis);
        if (!distance || !std::isfinite(*distance)) return std::nullopt;

        const Vector3 point = origin + axis * *distance;
        const Vector3 ray = Ray.EndPoint - Ray.StartPoint;
        const float rayDistance = (point - Ray.StartPoint).Dot(ray);
        if (rayDistance < 0.0f || rayDistance > ray.LengthSquared()) return std::nullopt;

        using DirectX::SimpleMath::Vector4;
        const Vector4 clip = Vector4::Transform(Vector4(point.x, point.y, point.z, 1.0f), ViewProjection);
        if (clip.w <= 0.0f || clip.z < 0.0f || clip.z > clip.w) return std::nullopt;
        return point;
    }

    /// 視線に最も近い点までの、軸上の符号付きの距離を返す。axis は単位ベクトル。視線とほぼ平行なら nullopt。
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
