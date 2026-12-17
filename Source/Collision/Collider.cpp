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
    shape = other.shape;
    type = other.type;
    IsEnabled = other.IsEnabled;
    IsTriggerFlag = other.IsTriggerFlag;
    IsCameraShape = other.IsCameraShape;
    Attack = other.Attack;
    Activation = other.Activation;
    sphere = other.sphere;
    capsule = other.capsule;
    cylinder = other.cylinder;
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
    if (first.shape > second.shape)
    {
        return IsColliding(second, first);
    }

    const Collider& a = first;
    const Collider& b = second;
    switch (a.shape)
    {
    case ColliderShape::Sphere:
        switch (b.shape)
        {
        case ColliderShape::Sphere: return IsCollisionSphere(a.sphere, b.sphere);
        case ColliderShape::Capsule: return IsCollisionSphereCapsule(a.sphere, b.capsule);
        case ColliderShape::Cylinder: return IsCollisionSphereCylinder(a.sphere, b.cylinder);
        case ColliderShape::OBB: return IsCollisionSphereOBB(a.sphere, b.obb);
        case ColliderShape::Quad: return IsCollisionSphereQuad(a.sphere, b.quad);
        case ColliderShape::Heightfield: return IsCollisionSphereHeightfield(a.sphere, b.heightfield);
        case ColliderShape::Ramp:
        {
            CollisionContact contact;
            return GetCapsuleRampContact({ a.sphere.Center, a.sphere.Center, a.sphere.Radius }, b.ramp, contact);
        }
        default: return false;
        }
    case ColliderShape::Capsule:
        switch (b.shape)
        {
        case ColliderShape::Capsule: return IsCollisionCapsule(a.capsule, b.capsule);
        case ColliderShape::Cylinder: return IsCollisionCapsuleCylinderApprox(a.capsule, b.cylinder);
        case ColliderShape::OBB: return IsCollisionCapsuleOBBApprox(a.capsule, b.obb);
        case ColliderShape::Quad: return IsCollisionCapsuleQuad(a.capsule, b.quad);
        case ColliderShape::Heightfield: return IsCollisionCapsuleHeightfield(a.capsule, b.heightfield);
        case ColliderShape::Ramp:
        {
            CollisionContact contact;
            return GetCapsuleRampContact(a.capsule, b.ramp, contact);
        }
        default: return false;
        }
    case ColliderShape::Cylinder: return b.shape == ColliderShape::Cylinder && IsCollisionCylinder(a.cylinder, b.cylinder);
    case ColliderShape::OBB: return b.shape == ColliderShape::OBB && IsCollisionOBB(a.obb, b.obb);
    default: return false;
    }
}

bool IntersectSegment(const Segment& segment, const Collider& collider, float& hitT)
{
    switch (collider.shape)
    {
    case ColliderShape::Sphere: return CollisionSegmentSphere(segment, collider.sphere, &hitT);
    case ColliderShape::Capsule: return CollisionSegmentCapsule(segment, collider.capsule, &hitT);
    case ColliderShape::Cylinder: return CollisionSegmentCylinder(segment, collider.cylinder, &hitT);
    case ColliderShape::OBB: return CollisionSegmentOBB(segment, collider.obb, &hitT);
    case ColliderShape::Ramp: return CollisionSegmentRamp(segment, collider.ramp, &hitT);
    case ColliderShape::Quad: return CollisionSegmentQuad(segment, collider.quad.Corners.data(), &hitT);
    case ColliderShape::Heightfield: return CollisionSegmentHeightfield(segment, collider.heightfield, &hitT);
    default: return false;
    }
}

Vector3 Collider::GetCenter() const
{
    switch (shape)
    {
    case ColliderShape::Sphere: return sphere.Center;
    case ColliderShape::Capsule: return (capsule.StartPoint + capsule.EndPoint) * 0.5f;
    case ColliderShape::Cylinder: return cylinder.Center;
    case ColliderShape::OBB: return obb.WorldCenter;
    case ColliderShape::Ramp: return ramp.BroadPhaseBounds.WorldCenter;
    case ColliderShape::Quad:
        return (quad.Corners[0] + quad.Corners[1] + quad.Corners[2] + quad.Corners[3]) * 0.25f;
    case ColliderShape::Heightfield: return heightfield.World.Translation();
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
    if (hurt.shape == ColliderShape::Capsule)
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
    if (hurt.shape == ColliderShape::Capsule)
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
