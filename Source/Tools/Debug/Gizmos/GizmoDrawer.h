#pragma once

#include <cstdint>
#include <DirectXCollision.h>
#include "Collision/CollisionGeometry.h"

class Camera;
struct Collider;

/// 当フレームのカメラを使う共通オーバーレイ。深度で隠さず表示する。
class GizmoDrawer final
{
public:
    GizmoDrawer(const Camera& camera, float width, float height);
    void DrawLine(const Vector3& start, const Vector3& end, std::uint32_t color, float thickness = 2.0f) const;
    void DrawCross(const Vector3& point, float halfSize, std::uint32_t color) const;
    void DrawCollider(const Collider& collider, std::uint32_t color, float thickness = 2.0f) const;
    void DrawAABB(const BoundingBoxAABB& bounds, std::uint32_t color, float thickness = 2.0f) const;
    void DrawOBB(const BoundingBoxOBB& bounds, std::uint32_t color, float thickness) const;
    /// 点が画面内にあるときだけ、その位置を中心に背景付きの文字を出す。
    void DrawLabel(const Vector3& point, const char* text, std::uint32_t color) const;

private:
    DirectX::BoundingFrustum m_ViewFrustum;
    Matrix m_View = Matrix::Identity;
    Matrix m_ViewProjection = Matrix::Identity;
    float m_Width = 0.0f;
    float m_Height = 0.0f;
};
