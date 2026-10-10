#include "Collider.h"

#include <utility>
#include <atomic>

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

    const auto& a = first;
    const auto& b = second;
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
