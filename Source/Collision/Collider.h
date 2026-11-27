#pragma once

#include <cstdint>
#include "Collision/CollisionGeometry.h"
#include "Collision/HeightfieldCollider.h"
#include "Collision/AttackSettings.h"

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
    Quad,
    Heightfield
};

enum class ColliderKind
{
    Body,   // 物理的な当たり判定用
    Hurt,   // ダメージを受ける判定用
    Attack, // 攻撃判定用
    Stage,  // ステージの当たり判定用
    Sensor  // センサー判定用
};

// 命中時点の値だけを保持する。攻撃者や Collider の寿命には依存しない。
struct HitInfo
{
    AttackSettings Attack;
    Vector3 Direction = Vector3::Forward;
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
    Vector3 GetCenter() const;
    bool IsTrigger() const { return IsTriggerFlag || kind == ColliderKind::Sensor; }

    ColliderType type = ColliderType::None;
    ColliderKind kind = ColliderKind::Body;
    bool IsEnabled = true;
    AttackSettings Attack; // kind が Attack の場合に使う。
    // 接触だけ通知し、移動用検索から除外できる。Sensor も Trigger として扱う。
    bool IsTriggerFlag = false;
    // 弾のように物体自体を表す攻撃判定だけをカメラの検索に使う。
    bool IsCameraShape = false;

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
    HeightfieldCollider heightfield{};

private:
    static ColliderId NextId();
    ColliderId m_Id;
};

bool IsColliding(const Collider& a, const Collider& b);

// 未対応の組み合わせと、実際の非衝突を区別する。
bool IsCollisionSupported(ColliderType first, ColliderType second);

// 線段が形状に最初に触れる位置を、線段上の割合 hitT で返す。形状の種類を呼び出し側に意識させない。
bool IntersectSegment(const Segment& segment, const Collider& collider, float& hitT);

// 近接は持ち主の前方、遠隔は攻撃中心から受け側中心への水平向き。
HitInfo MakeHitInfo(const Collider& attack, const Collider& hurt, const Vector3& ownerForward);

// 弾の命中効果の置き方。向きは受け側の中心軸から接触点への外向き（表面の法線の代わり）、
// 位置はその向きに沿ったカプセルの表面（カプセル以外は中心）。向きが決まらなければ fallbackDirection を使う。どちらの向きも正規化して返す。
struct HitEffectPlacement
{
    Vector3 Position;
    Vector3 Direction;
};
HitEffectPlacement PlaceHitEffect(const Collider& hurt, const Vector3& contact, const Vector3& fallbackDirection);
// 地形に当たった弾の命中効果の向き。地形の法線は求めないので、飛んできた向きの逆（正規化済み）で代える。
Vector3 MakeBounceDirection(const Vector3& velocity);
