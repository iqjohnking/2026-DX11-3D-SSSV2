/// @file
/// @brief オブジェクトが持つ衝突形状と、形状に対する線分判定・命中効果の計算。

#pragma once

#include <cstdint>
#include "Collision/CollisionGeometry.h"
#include "Collision/HeightfieldCollider.h"
#include "Collision/AttackSettings.h"

struct HitInfo;

using ColliderId = std::uint64_t;

enum class ColliderShape
{
    None,
    Sphere,
    Capsule,
    Cylinder,
    OBB,
    Ramp,
    Quad,
    Heightfield
};

enum class ColliderType
{
    Body,    // 物理的な当たり判定用
    Hurtbox, // ダメージを受ける判定用
    Hitbox,  // 攻撃判定用
    Stage,   // ステージの当たり判定用
    Sensor   // センサー判定用
};

/// 衝突形状、用途、通知に使う識別子と攻撃設定をまとめる。
struct Collider
{
    Collider();
    /// 形状や設定を複製し、新しい Collider ID を割り当てる。
    Collider(const Collider& other);
    /// 移動元の ID を引き継ぎ、移動元には新しい ID を割り当てる。
    Collider(Collider&& other) noexcept;
    /// 形状や設定を上書きし、代入先の ID は保つ。
    Collider& operator=(const Collider& other);
    /// 移動元の ID を引き継ぎ、移動元には新しい ID を割り当てる。自己代入では何もしない。
    Collider& operator=(Collider&& other) noexcept;
    ColliderId GetId() const { return m_Id; }
    Vector3 GetCenter() const;
    bool IsTrigger() const { return IsTriggerFlag || type == ColliderType::Sensor; }

    ColliderShape shape = ColliderShape::None;
    ColliderType type = ColliderType::Body;
    bool IsEnabled = true;
    AttackSettings Attack; // type が Hitbox の場合に使う。
    /// 同じ Collider で攻撃を出し直すたびに持ち主が一つ増やす。受け側が同じ判定の別の攻撃を見分けるのに使う。
    std::uint32_t Activation = 0;
    /// 接触だけ通知し、移動用検索から除外できる。Sensor も Trigger として扱う。
    bool IsTriggerFlag = false;
    /// 地形や Body 以外でも、子機弾のように物体自体を表す形状をカメラの検索対象にできる。
    bool IsCameraShape = false;

    CollisionBoundingSphere sphere{};
    BoundingCapsule capsule{};
    BoundingCylinder cylinder{};
    BoundingBoxOBB obb{};
    RampCollider ramp{};
    QuadCollider quad{};
    HeightfieldCollider heightfield{};

private:
    static ColliderId NextId();
    ColliderId m_Id;
};

bool IsColliding(const Collider& a, const Collider& b);

/// 線段が形状に最初に触れる位置を、線段上の割合 hitT で返す。形状の種類を呼び出し側に意識させない。
bool IntersectSegment(const Segment& segment, const Collider& collider, float& hitT);

/// 近接は持ち主の前方、遠隔は攻撃中心から受け側中心への水平向きを使う。
/// 水平向きが取れなければ持ち主の前方、さらに無効なら Forward を使う。返す向きは正規化する。
HitInfo MakeHitInfo(const Collider& attack, const Collider& hurt, const Vector3& ownerForward);

/// 命中エフェクトの発生位置と向き。
struct HitEffectPlacement
{
    Vector3 Position;
    Vector3 Direction;
};
/// 被弾側の形状に合わせて命中エフェクトの表示位置と向きを決める。
/// 接触点に向かう外向きを求め、カプセルならその表面、それ以外なら形状の中心にエフェクトを置く。
/// 外向きが決まらない場合は fallbackDirection を使い、その向きも長さがほぼ 0 なら上向きにする。返す向きは正規化する。
HitEffectPlacement PlaceHitEffect(const Collider& hurt, const Vector3& contact, const Vector3& fallbackDirection);
/// 地形への命中効果に使う、弾の速度と逆の単位ベクトル。速度がほぼ 0 なら上向きを返す。
Vector3 MakeBounceDirection(const Vector3& velocity);
