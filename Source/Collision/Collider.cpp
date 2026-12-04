#include "Collision/Collider.h"

#include <atomic>
#include <cmath>
#include <utility>

#include "Collision/HitInfo.h"

// ===== 準備 =====

Collider::Collider() : m_Id(NextId()) {}

Collider::Collider(const Collider& other) : Collider() { *this = other; }

Collider::Collider(Collider&& other) noexcept : Collider() { *this = std::move(other); }

// ===== 細部 =====

ColliderId Collider::NextId()
{
    static std::atomic<ColliderId> s_NextId{1};
    return s_NextId.fetch_add(1, std::memory_order_relaxed);
}

Collider& Collider::operator=(const Collider& other)
{
    // 形状の上書きでは、更新先の Collider Id を維持する。
    type = other.type;
    kind = other.kind;
    IsEnabled = other.IsEnabled;
    IsTriggerFlag = other.IsTriggerFlag;
    IsCameraShape = other.IsCameraShape;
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
    heightfield = other.heightfield;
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

bool IsColliding(const Collider& first, const Collider& second)
{
    if (!first.IsEnabled || !second.IsEnabled)
    {
        return false;
    }
    if (first.type > second.type)
    {
        return IsColliding(second, first);
    }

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
        case ColliderType::Heightfield: return CollisionSegmentHeightfield(a.segment, b.heightfield);
        default: return false;
        }
    case ColliderType::Plane:
        switch (b.type)
        {
        case ColliderType::Sphere: return IsCollisionSpherePlane(b.sphere, a.plane);
        case ColliderType::Capsule: return IsCollisionCapsulePlane(b.capsule, a.plane);
        case ColliderType::AABB: return IsCollisionAABBPlane(b.aabb, a.plane);
        case ColliderType::OBB: return IsCollisionOBBPlane(b.obb, a.plane);
        default: return false;
        }
    case ColliderType::Sphere:
        switch (b.type)
        {
        case ColliderType::Sphere: return IsCollisionSphere(a.sphere, b.sphere);
        case ColliderType::Capsule: return IsCollisionSphereCapsule(a.sphere, b.capsule);
        case ColliderType::Cylinder: return IsCollisionSphereCylinder(a.sphere, b.cylinder);
        case ColliderType::AABB: return IsCollisionSphereAABB(a.sphere, b.aabb);
        case ColliderType::OBB: return IsCollisionSphereOBB(a.sphere, b.obb);
        case ColliderType::Quad: return IsCollisionSphereQuad(a.sphere, b.quad);
        case ColliderType::Heightfield: return IsCollisionSphereHeightfield(a.sphere, b.heightfield);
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
        case ColliderType::Capsule: return IsCollisionCapsule(a.capsule, b.capsule);
        case ColliderType::Cylinder: return IsCollisionCapsuleCylinderApprox(a.capsule, b.cylinder);
        case ColliderType::AABB: return IsCollisionCapsuleAABBApprox(a.capsule, b.aabb);
        case ColliderType::OBB: return IsCollisionCapsuleOBBApprox(a.capsule, b.obb);
        case ColliderType::Quad: return IsCollisionCapsuleQuad(a.capsule, b.quad);
        case ColliderType::Heightfield: return IsCollisionCapsuleHeightfield(a.capsule, b.heightfield);
        case ColliderType::Ramp:
        {
            CollisionContact contact;
            return GetCapsuleRampContact(a.capsule, b.ramp, contact);
        }
        default: return false;
        }
    case ColliderType::Cylinder: return b.type == ColliderType::Cylinder && IsCollisionCylinder(a.cylinder, b.cylinder);
    case ColliderType::AABB: return b.type == ColliderType::AABB && IsCollisionAABB(a.aabb, b.aabb);
    case ColliderType::OBB: return b.type == ColliderType::OBB && IsCollisionOBB(a.obb, b.obb);
    default: return false;
    }
}

bool IsCollisionSupported(ColliderType first, ColliderType second)
{
    if (first > second)
    {
        std::swap(first, second);
    }
    switch (first)
    {
    case ColliderType::Segment:
        return second == ColliderType::Plane || second == ColliderType::Sphere ||
               second == ColliderType::Capsule || second == ColliderType::Cylinder ||
               second == ColliderType::AABB || second == ColliderType::OBB ||
               second == ColliderType::Ramp || second == ColliderType::Quad || second == ColliderType::Heightfield;
    case ColliderType::Plane:
        return second == ColliderType::Sphere || second == ColliderType::Capsule ||
               second == ColliderType::AABB || second == ColliderType::OBB;
    case ColliderType::Sphere:
        return second == ColliderType::Sphere || second == ColliderType::Capsule ||
               second == ColliderType::Cylinder || second == ColliderType::AABB ||
               second == ColliderType::OBB || second == ColliderType::Ramp || second == ColliderType::Quad ||
               second == ColliderType::Heightfield;
    case ColliderType::Capsule:
        return second == ColliderType::Capsule || second == ColliderType::Cylinder ||
               second == ColliderType::AABB || second == ColliderType::OBB ||
               second == ColliderType::Ramp || second == ColliderType::Quad || second == ColliderType::Heightfield;
    case ColliderType::Cylinder: return second == ColliderType::Cylinder;
    case ColliderType::AABB: return second == ColliderType::AABB;
    case ColliderType::OBB: return second == ColliderType::OBB;
    default: return false;
    }
}

bool IntersectSegment(const Segment& segment, const Collider& collider, float& hitT)
{
    switch (collider.type)
    {
    case ColliderType::Plane: return CollisionSegmentPlane(segment, collider.plane, nullptr, &hitT);
    case ColliderType::Sphere: return CollisionSegmentSphere(segment, collider.sphere, &hitT);
    case ColliderType::Capsule: return CollisionSegmentCapsule(segment, collider.capsule, &hitT);
    case ColliderType::Cylinder: return CollisionSegmentCylinder(segment, collider.cylinder, &hitT);
    case ColliderType::AABB: return CollisionSegmentAABB(segment, collider.aabb, &hitT);
    case ColliderType::OBB: return CollisionSegmentOBB(segment, collider.obb, &hitT);
    case ColliderType::Ramp: return CollisionSegmentRamp(segment, collider.ramp, &hitT);
    case ColliderType::Quad: return CollisionSegmentQuad(segment, collider.quad.Corners.data(), &hitT);
    case ColliderType::Heightfield: return CollisionSegmentHeightfield(segment, collider.heightfield, &hitT);
    default: return false;
    }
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
    case ColliderType::Heightfield: return heightfield.World.Translation();
    default: return Vector3::Zero;
    }
}

namespace
{
    // 水平成分が有限で、正規化できる長さを持つか。
    bool IsHorizontalDirectionPresent(const Vector3& direction)
    {
        return std::isfinite(direction.x) && std::isfinite(direction.z) &&
            direction.LengthSquared() > 1.0e-6f;
    }
}

HitInfo MakeHitInfo(const Collider& attack, const Collider& hurt, const Vector3& ownerForward)
{
    HitInfo hit;
    hit.Attack = attack.Attack;
    hit.Direction = ownerForward;
    if (hit.Attack.Type == AttackType::Ranged)
    {
        hit.Direction = hurt.GetCenter() - attack.GetCenter();
    }
    hit.Direction.y = 0.0f;
    // 中心が重なった場合は持ち主の前方、無効なら固定方向へ退避する。
    if (!IsHorizontalDirectionPresent(hit.Direction))
    {
        hit.Direction = Vector3(ownerForward.x, 0.0f, ownerForward.z);
    }
    if (!IsHorizontalDirectionPresent(hit.Direction))
    {
        hit.Direction = Vector3::Forward;
    }
    hit.Direction.Normalize();
    return hit;
}

HitEffectPlacement PlaceHitEffect(const Collider& hurt, const Vector3& contact, const Vector3& fallbackDirection)
{
    HitEffectPlacement placement{hurt.GetCenter(), fallbackDirection};
    if (hurt.type == ColliderType::Capsule)
    {
        const Segment point{contact, contact};
        const Segment axis{hurt.capsule.StartPoint, hurt.capsule.EndPoint};
        float pointT = 0.0f;
        float axisT = 0.0f;
        Vector3 closestOnPoint;
        ClosestPtSegmentSegment(point, axis, pointT, axisT, closestOnPoint, placement.Position);
    }
    const Vector3 outward = contact - placement.Position;
    if (outward.LengthSquared() > 1.0e-6f)
    {
        placement.Direction = outward;
    }
    if (placement.Direction.LengthSquared() <= 1.0e-6f)
    {
        placement.Direction = Vector3::Up;
    }
    placement.Direction.Normalize();
    // 軸から外向きに半径ぶん出し、弾が当たったカプセルの表面から噴き出させる。
    if (hurt.type == ColliderType::Capsule)
    {
        placement.Position += placement.Direction * hurt.capsule.Radius;
    }
    return placement;
}

Vector3 MakeBounceDirection(const Vector3& velocity)
{
    if (velocity.LengthSquared() <= 1.0e-6f) return Vector3::Up;

    Vector3 direction = -velocity;
    direction.Normalize();
    return direction;
}
