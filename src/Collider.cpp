#include "Collider.h"

#include <utility>
#include <atomic>
#include <cmath>

ColliderId Collider::NextId()
{
    static std::atomic<ColliderId> next{1};
    return next.fetch_add(1, std::memory_order_relaxed);
}

Collider::Collider() : m_Id(NextId()) {}
Collider::Collider(const Collider& other) : Collider() { *this = other; }
Collider::Collider(Collider&& other) noexcept : Collider() { *this = std::move(other); }

Collider& Collider::operator=(const Collider& other)
{
    // 形状の上書きでは、更新先の Collider Id を維持する。
    type = other.type;
    kind = other.kind;
    Enabled = other.Enabled;
    Trigger = other.Trigger;
    Attack = other.Attack;
    segment = other.segment;
    plane = other.plane;
    planeSize = other.planeSize;
    sphere = other.sphere;
    capsule = other.capsule;
    cylinder = other.cylinder;
    aabb = other.aabb;
    obb = other.obb;
    ramp = other.ramp;
    quad = other.quad;
    return *this;
}

Collider& Collider::operator=(Collider&& other) noexcept
{
    if (this != &other)
    {
        *this = static_cast<const Collider&>(other);
        m_Id = std::exchange(other.m_Id, NextId());
    }
    return *this;
}

bool CheckCollision(const Collider& first, const Collider& second)
{
    if (!first.Enabled || !second.Enabled)
        return false;
    if (first.type > second.type)
        return CheckCollision(second, first);

    const Collider& a = first;
    const Collider& b = second;
    switch (a.type)
    {
    case ColliderType::Segment:
        switch (b.type)
        {
        case ColliderType::Plane: return CollisionSegmentPlane(a.segment, b.plane);
        case ColliderType::Sphere: return CollisionSegmentSphere(a.segment, b.sphere);
        case ColliderType::Capsule: return CollisionSegmentCapsule(a.segment, b.capsule);
        case ColliderType::Cylinder: return CollisionSegmentCylinder(a.segment, b.cylinder);
        case ColliderType::AABB: return CollisionSegmentAABB(a.segment, b.aabb);
        case ColliderType::OBB: return CollisionSegmentOBB(a.segment, b.obb);
        case ColliderType::Ramp: return CollisionSegmentRamp(a.segment, b.ramp);
        case ColliderType::Quad: return CollisionSegmentQuad(a.segment, b.quad.Corners.data());
        default: return false;
        }
    case ColliderType::Plane:
        switch (b.type)
        {
        case ColliderType::Sphere: return CollisionSpherePlane(b.sphere, a.plane);
        case ColliderType::Capsule: return CollisionCapsulePlane(b.capsule, a.plane);
        case ColliderType::AABB: return CollisionAABBPlane(b.aabb, a.plane);
        case ColliderType::OBB: return CollisionOBBPlane(b.obb, a.plane);
        default: return false;
        }
    case ColliderType::Sphere:
        switch (b.type)
        {
        case ColliderType::Sphere: return CollisionSphere(a.sphere, b.sphere);
        case ColliderType::Capsule: return CollisionSphereCapsule(a.sphere, b.capsule);
        case ColliderType::Cylinder: return CollisionSphereCylinder(a.sphere, b.cylinder);
        case ColliderType::AABB: return CollisionSphereAABB(a.sphere, b.aabb);
        case ColliderType::OBB: return CollisionSphereOBB(a.sphere, b.obb);
        case ColliderType::Quad: return CollisionSphereQuad(a.sphere, b.quad);
        case ColliderType::Ramp:
        {
            CollisionContact contact;
            return GetCapsuleRampContact({ a.sphere.Center, a.sphere.Center, a.sphere.Radius }, b.ramp, contact);
        }
        default: return false;
        }
    case ColliderType::Capsule:
        switch (b.type)
        {
        case ColliderType::Capsule: return CollisionCapsule(a.capsule, b.capsule);
        case ColliderType::Cylinder: return CollisionCapsuleCylinderApprox(a.capsule, b.cylinder);
        case ColliderType::AABB: return CollisionCapsuleAABBApprox(a.capsule, b.aabb);
        case ColliderType::OBB: return CollisionCapsuleOBBApprox(a.capsule, b.obb);
        case ColliderType::Quad: return CollisionCapsuleQuad(a.capsule, b.quad);
        case ColliderType::Ramp:
        {
            CollisionContact contact;
            return GetCapsuleRampContact(a.capsule, b.ramp, contact);
        }
        default: return false;
        }
    case ColliderType::Cylinder: return b.type == ColliderType::Cylinder && CollisionCylinder(a.cylinder, b.cylinder);
    case ColliderType::AABB: return b.type == ColliderType::AABB && CollisionAABB(a.aabb, b.aabb);
    case ColliderType::OBB: return b.type == ColliderType::OBB && CollisionOBB(a.obb, b.obb);
    default: return false;
    }
}

bool IsCollisionSupported(ColliderType first, ColliderType second)
{
    if (first > second)
        std::swap(first, second);
    switch (first)
    {
    case ColliderType::Segment:
        return second == ColliderType::Plane || second == ColliderType::Sphere ||
               second == ColliderType::Capsule || second == ColliderType::Cylinder ||
               second == ColliderType::AABB || second == ColliderType::OBB ||
               second == ColliderType::Ramp || second == ColliderType::Quad;
    case ColliderType::Plane:
        return second == ColliderType::Sphere || second == ColliderType::Capsule ||
               second == ColliderType::AABB || second == ColliderType::OBB;
    case ColliderType::Sphere:
        return second == ColliderType::Sphere || second == ColliderType::Capsule ||
               second == ColliderType::Cylinder || second == ColliderType::AABB ||
               second == ColliderType::OBB || second == ColliderType::Ramp || second == ColliderType::Quad;
    case ColliderType::Capsule:
        return second == ColliderType::Capsule || second == ColliderType::Cylinder ||
               second == ColliderType::AABB || second == ColliderType::OBB ||
               second == ColliderType::Ramp || second == ColliderType::Quad;
    case ColliderType::Cylinder: return second == ColliderType::Cylinder;
    case ColliderType::AABB: return second == ColliderType::AABB;
    case ColliderType::OBB: return second == ColliderType::OBB;
    default: return false;
    }
}

// 攻撃共通の初期値。各招式では必要な項目だけを上書きする。
AttackSettings::AttackSettings()
    : Damage(1),
      Type(AttackType::Melee),
      Strength(HitStrength::Medium),
      KnockbackSpeed(4.0f),
      LaunchSpeed(0.0f),
      KnockbackSeconds(0.20f),
      ShakeDistance(0.035f),
      ShakeSeconds(0.12f)
{
}

bool AttackSettings::IsValid() const
{
    const auto valid = [](float value) { return std::isfinite(value) && value >= 0.0f; };
    return Damage > 0 && Type >= AttackType::Melee && Type <= AttackType::Ranged &&
        Strength >= HitStrength::None && Strength <= HitStrength::Heavy &&
        valid(KnockbackSpeed) && valid(LaunchSpeed) && valid(KnockbackSeconds) &&
        valid(ShakeDistance) && valid(ShakeSeconds);
}

Vector3 Collider::GetCenter() const
{
    switch (type)
    {
    case ColliderType::Segment: return (segment.StartPoint + segment.EndPoint) * 0.5f;
    case ColliderType::Plane: return plane.Point;
    case ColliderType::Sphere: return sphere.Center;
    case ColliderType::Capsule: return (capsule.StartPoint + capsule.EndPoint) * 0.5f;
    case ColliderType::Cylinder: return cylinder.Center;
    case ColliderType::AABB: return (aabb.Min + aabb.Max) * 0.5f;
    case ColliderType::OBB: return obb.WorldCenter;
    case ColliderType::Ramp: return ramp.BroadPhaseBounds.WorldCenter;
    case ColliderType::Quad:
        return (quad.Corners[0] + quad.Corners[1] + quad.Corners[2] + quad.Corners[3]) * 0.25f;
    default: return Vector3::Zero;
    }
}

HitInfo MakeHitInfo(const Collider& attack, const Collider& hurt, const Vector3& ownerForward)
{
    HitInfo hit;
    hit.Attack = attack.Attack;
    hit.Direction = ownerForward;
    if (hit.Attack.Type == AttackType::Ranged)
        hit.Direction = hurt.GetCenter() - attack.GetCenter();
    hit.Direction.y = 0.0f;
    const auto hasDirection = [](const Vector3& direction)
    {
        return std::isfinite(direction.x) && std::isfinite(direction.z) &&
            direction.LengthSquared() > 1.0e-6f;
    };
    // 中心が重なった場合は持ち主の前方、無効なら固定方向へ退避する。
    if (!hasDirection(hit.Direction))
        hit.Direction = Vector3(ownerForward.x, 0.0f, ownerForward.z);
    if (!hasDirection(hit.Direction))
        hit.Direction = Vector3::Forward;
    hit.Direction.Normalize();
    return hit;
}
