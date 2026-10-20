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

// 攻撃の方向規則と、受け側へ渡す反応の強さ。
enum class AttackType { Melee, Ranged };
enum class HitStrength { None, Light, Medium, Heavy };

// 攻撃の調整値は攻撃側の資料檔に置く。既定値は被弾反応のない中性値。
struct AttackSettings
{
    int Damage = 0;
    AttackType Type = AttackType::Melee;
    HitStrength Strength = HitStrength::None;
    float KnockbackSpeed = 0.0f;   // 水平方向の初速。
    float LaunchSpeed = 0.0f;      // Heavy の上向き初速。0 なら水平だけ。
    float KnockbackSeconds = 0.0f;
    float ShakeDistance = 0.0f;    // Light のモデルだけの揺れ幅。
    float ShakeSeconds = 0.0f;
    bool IsValid() const;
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
    bool IsTrigger() const { return Trigger || kind == ColliderKind::Sensor; }

    ColliderType type = ColliderType::None;
    ColliderKind kind = ColliderKind::Body;
    bool Enabled = true;
    AttackSettings Attack; // kind が Attack の場合に使う。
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

// 近接は持ち主の前方、遠隔は攻撃中心から受け側中心への水平向き。
HitInfo MakeHitInfo(const Collider& attack, const Collider& hurt, const Vector3& ownerForward);
