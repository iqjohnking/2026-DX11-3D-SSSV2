#pragma once

#include <cstdint>
#include "CollisionGeometry.h"

using ColliderId = std::uint64_t;

enum class ColliderType
{
    None,
    Segment,
    Plane,
    Sphere,
    Capsule,
    Cylinder,
    AABB,
    OBB,
    Ramp,
    Quad
};

enum class ColliderKind
{
    Body,   // 物理的な当たり判定用
    Hurt,   // ダメージを受ける判定用
    Attack, // 攻撃判定用
    Stage,  // ステージの当たり判定用
    Sensor  // センサー判定用
};

struct Collider
{
    // コピーは新しい Collider、移動は同じ Collider の場所の変更として扱う。
    Collider();
    Collider(const Collider& other);
    Collider(Collider&& other) noexcept;
    Collider& operator=(const Collider& other);
    Collider& operator=(Collider&& other) noexcept;
    ColliderId GetId() const { return m_Id; }
    bool IsTrigger() const { return Trigger || kind == ColliderKind::Sensor; }

    ColliderType type = ColliderType::None;
    ColliderKind kind = ColliderKind::Body;
    bool Enabled = true;
    // 接触だけ通知し、移動用検索から除外できる。Sensor も Trigger として扱う。
    bool Trigger = false;

    Segment segment{};
    CollisionPlane plane{};
    float planeSize = 10.0f;
    CollisionBoundingSphere sphere{};
    BoundingCapsule capsule{};
    BoundingCylinder cylinder{};
    BoundingBoxAABB aabb{};
    BoundingBoxOBB obb{};
    RampCollider ramp{};
    QuadCollider quad{};

private:
    static ColliderId NextId();
    ColliderId m_Id;
};

bool CheckCollision(const Collider& a, const Collider& b);

// 未対応の組み合わせと、実際の非衝突を区別する。
bool IsCollisionSupported(ColliderType first, ColliderType second);
