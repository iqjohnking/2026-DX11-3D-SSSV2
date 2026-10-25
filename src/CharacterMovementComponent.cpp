#include "CharacterMovementComponent.h"
#include "StageCollisionData.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "EnvironmentSurfaceQuery.h"
#include "Transform.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr float kMaximumFrameSeconds = 0.25f;
    constexpr float kPhysicsStepSeconds = 1.0f / 120.0f;
    constexpr float kLedgeLookAheadDistance = 0.15f;
}

// キャラクターの移動ステップを表す構造体
struct CharacterMovementComponent::MovementStep
{
    Vector3 m_Position;
    Vector3 m_Scale;
    const BoundingBoxAABB& m_LocalAABB;
    const StageCollisionData& m_Collision;
    Vector3 m_Velocity;
    bool m_IsGrounded;
    Vector3 m_SlopeSlideVelocity{};

    static constexpr float kGroundNormalThreshold = 0.707f; // cos(45°)
    static constexpr float kGroundProbeDistance = 0.08f; // 接地判定のための足元の高さ
    static constexpr float kMaxStepHeight = 0.1f; // 足元の段差を登れる高さ
    static constexpr float kRampFollowDistance = 0.50f; // 斜面の上り下りで、接地判定のために足元を追従する距離
    static constexpr float kCollisionSkinWidth = 0.001f; // 壁や天井の接触時に、キャラクターが少し押し出される距離
    static constexpr int kMinimumFootSupportSamples = 3;
    static constexpr int kMinimumCylinderSupportSamples = 1;
    static constexpr float kSteepSlopeNormalY = 0.64278761f; // cos(50度)。これより急な面は壁として扱う。
    static constexpr float kSteepSlopeSlideSpeed = 4.0f;
    BoundingCapsule BuildCapsuleAt(const Vector3& position) const;
    bool FindWallContact(
        const BoundingCapsule& capsule,
        const Vector3& horizontalDisplacement,
        CollisionContact& outContact) const;
    bool FindPlatformWallContact(
        const BoundingCapsule& capsule,
        const Vector3& horizontalDisplacement,
        CollisionContact& outContact) const;
    bool FindRampWallContact(
        const BoundingCapsule& capsule,
        const Vector3& horizontalDisplacement,
        CollisionContact& outContact) const;
    bool FindCeilingContact(const BoundingCapsule& capsule, CollisionContact& outContact) const;
    bool FindTerrainGround(float minY, float maxY, float& outHeight) const;
    bool FindPlatformGround(float minY, float maxY, float& outHeight) const;
    bool FindWalkableRampGround(float minY, float maxY, float& outHeight) const;
    bool TryStepMovement(const Vector3& startPosition, bool hadWallContact);
    void ResolveHorizontalMovement(Vector3& velocity, float deltaTime);
    void ResolveVerticalMovement(Vector3& velocity, float deltaTime);
    void UpdateGroundProbe();
    void ApplySteepRampSlide(float deltaTime);
};

BoundingCapsule CharacterMovementComponent::MovementStep::BuildCapsuleAt(const Vector3& position) const
{
    const Vector3 localSize = m_LocalAABB.Max - m_LocalAABB.Min;
    const float localCenterY = (m_LocalAABB.Min.y + m_LocalAABB.Max.y) * 0.5f;
    const float localRadius = std::min(localSize.x, localSize.z) * 0.5f;
    const float localHalfHeight = localSize.y * 0.5f;
    const float localSegmentHalfLength = std::max(localHalfHeight - localRadius, 0.0f);
    const float scaledSegmentHalfLength = localSegmentHalfLength * std::abs(m_Scale.y);
    const Vector3 worldCenter(position.x, position.y + localCenterY * m_Scale.y, position.z);

    BoundingCapsule capsule{};
    capsule.StartPoint = worldCenter - Vector3::Up * scaledSegmentHalfLength;
    capsule.EndPoint = worldCenter + Vector3::Up * scaledSegmentHalfLength;
    capsule.Radius = localRadius * std::min(std::abs(m_Scale.x), std::abs(m_Scale.z));
    return capsule;
}

bool CharacterMovementComponent::MovementStep::FindWallContact(
    const BoundingCapsule& capsule,
    const Vector3& horizontalDisplacement,
    CollisionContact& outContact) const
{
    CollisionContact platformContact{};
    CollisionContact rampContact{};
    const bool hasPlatform = FindPlatformWallContact(capsule, horizontalDisplacement, platformContact);
    const bool hasRamp = FindRampWallContact(capsule, horizontalDisplacement, rampContact);
    if (!hasPlatform && !hasRamp)
    {
        outContact = {};
        return false;
    }
    outContact = (hasRamp && (!hasPlatform || rampContact.PenetrationDepth > platformContact.PenetrationDepth))
                     ? rampContact
                     : platformContact;
    return true;
}

bool CharacterMovementComponent::MovementStep::FindPlatformWallContact(
    const BoundingCapsule& capsule,
    const Vector3& horizontalDisplacement,
    CollisionContact& outContact) const
{
    outContact = {};
    bool found = false;
    float deepestPenetration = -1.0f;
    const float capsuleBottomY = std::min(capsule.StartPoint.y, capsule.EndPoint.y) - capsule.Radius;
    const auto tryPlatformContact = [&](const BoundingBoxOBB& body)
    {
        const float platformTopY = body.WorldCenter.y + body.LengthY * 0.5f;
        if (capsuleBottomY >= platformTopY - kCollisionSkinWidth)
        {
            return;
        }

        CollisionContact contact{};
        const bool hasContact = (horizontalDisplacement.LengthSquared() > 1.0e-6f)
                                    ? GetSweptCapsuleOBBEntryContact(capsule, horizontalDisplacement, body, contact)
                                    : GetCapsuleOBBContact(capsule, body, contact);
        if (!hasContact)
        {
            return;
        }
        if (std::abs(contact.Normal.y) < kGroundNormalThreshold && contact.PenetrationDepth > deepestPenetration)
        {
            outContact = contact;
            deepestPenetration = contact.PenetrationDepth;
            found = true;
        }
    };
    const auto tryCylinderContact = [&](const BoundingCylinder& body)
    {
        const float platformTopY = body.Center.y + body.Height * 0.5f;
        if (capsuleBottomY >= platformTopY - kCollisionSkinWidth)
        {
            return;
        }

        CollisionContact contact{};
        const bool hasContact =
            (horizontalDisplacement.LengthSquared() > 1.0e-6f)
                ? GetSweptCapsuleCylinderEntryContact(capsule, horizontalDisplacement, body, contact)
                : GetCapsuleCylinderContact(capsule, body, contact);
        if (hasContact && std::abs(contact.Normal.y) < kGroundNormalThreshold &&
            contact.PenetrationDepth > deepestPenetration)
        {
            outContact = contact;
            deepestPenetration = contact.PenetrationDepth;
            found = true;
        }
    };

    for (const Collider& platform : m_Collision.Platforms)
    {
        if (platform.type == ColliderType::OBB)
        {
            tryPlatformContact(platform.obb);
        }
        else if (platform.type == ColliderType::Cylinder)
        {
            tryCylinderContact(platform.cylinder);
        }
    }
    return found;
}

bool CharacterMovementComponent::MovementStep::FindRampWallContact(
    const BoundingCapsule& capsule,
    const Vector3& horizontalDisplacement,
    CollisionContact& outContact) const
{
    outContact = {};
    bool found = false;
    float deepestPenetration = -1.0f;
    for (const RampCollider& ramp : m_Collision.Ramps)
    {
        CollisionContact contact{};
        const bool hasContact =
            (horizontalDisplacement.LengthSquared() > 1.0e-6f)
                ? GetSweptCapsuleRampEntryContact(
                    capsule,
                    horizontalDisplacement,
                    ramp,
                    contact,
                    -kGroundNormalThreshold,
                    kSteepSlopeNormalY)
                : GetCapsuleRampContact(capsule, ramp, contact, -kGroundNormalThreshold, kSteepSlopeNormalY);
        if (!hasContact || contact.Normal.y < -kGroundNormalThreshold || contact.Normal.y >= kSteepSlopeNormalY)
        {
            continue;
        }

        if (contact.PenetrationDepth > deepestPenetration)
        {
            outContact = contact;
            deepestPenetration = contact.PenetrationDepth;
            found = true;
        }
    }
    return found;
}

// 天井との接触を判定する。天井の接触は、キャラクターが上方向に移動している場合のみ判定する。
bool CharacterMovementComponent::MovementStep::FindCeilingContact(const BoundingCapsule& capsule, CollisionContact& outContact) const
{
    outContact = {};
    bool found = false;
    float deepestPenetration = -1.0f;
    const auto tryContact = [&](const BoundingBoxOBB& body)
    {
        CollisionContact contact{};
        if (GetCapsuleOBBContact(capsule, body, contact) &&
            contact.Normal.y <= -kGroundNormalThreshold &&
            contact.PenetrationDepth > deepestPenetration)
        {
            outContact = contact;
            deepestPenetration = contact.PenetrationDepth;
            found = true;
        }
    };
    const auto tryCylinderContact = [&](const BoundingCylinder& body)
    {
        CollisionContact contact{};
        if (GetCapsuleCylinderContact(capsule, body, contact) && contact.Normal.y <= -kGroundNormalThreshold &&
            contact.PenetrationDepth > deepestPenetration)
        {
            outContact = contact;
            deepestPenetration = contact.PenetrationDepth;
            found = true;
        }
    };

    for (const Collider& platform : m_Collision.Platforms)
    {
        if (platform.type == ColliderType::OBB)
            tryContact(platform.obb);
        else if (platform.type == ColliderType::Cylinder)
            tryCylinderContact(platform.cylinder);
    }

    for (const RampCollider& ramp : m_Collision.Ramps)
    {
        CollisionContact contact{};
        if (GetCapsuleRampContact(capsule, ramp, contact, -1.0f, -kGroundNormalThreshold) &&
            contact.Normal.y <= -kGroundNormalThreshold && contact.PenetrationDepth > deepestPenetration)
        {
            outContact = contact;
            deepestPenetration = contact.PenetrationDepth;
            found = true;
        }
    }

    return found;
}

bool CharacterMovementComponent::MovementStep::FindTerrainGround(float minY, float maxY, float& outHeight) const
{
    bool found = false;
    outHeight = -std::numeric_limits<float>::max();

    for (const QuadCollider& surface : m_Collision.WalkableSurfaces)
    {
        EnvironmentSurfaceQuery::SurfaceHit hit{};
        if (EnvironmentSurfaceQuery::FindTerrainSurface(surface, m_Position, minY, maxY, hit) && hit.Height > outHeight)
        {
            outHeight = hit.Height;
            found = true;
        }
    }
    return found;
}

// 足元の段差を登れるか判定し、登れる場合は段差の上に移動する。
bool CharacterMovementComponent::MovementStep::FindPlatformGround(float minY, float maxY, float& outHeight) const
{
    bool found = false;
    outHeight = -std::numeric_limits<float>::max();
    const float sampleRadius = BuildCapsuleAt(m_Position).Radius;
    for (const Collider& platform : m_Collision.Platforms)
    {
        EnvironmentSurfaceQuery::SurfaceHit surface{};
        if (platform.type == ColliderType::OBB)
        {
            const BoundingBoxOBB& box = platform.obb;
            const bool supported = EnvironmentSurfaceQuery::HasPlatformSupport(
                box,
                m_Position,
                sampleRadius,
                kMinimumFootSupportSamples);
            // 小さい時間刻みでも低い段差を登れるよう、足先が届く高さだけ一地点の支持を認める。
            const float topHeight = box.WorldCenter.y + box.LengthY * 0.5f;
            const bool lowStepSupport = !supported &&
                std::abs(topHeight - m_Position.y) <= kMaxStepHeight + kCollisionSkinWidth &&
                EnvironmentSurfaceQuery::HasPlatformSupport(box, m_Position, sampleRadius, 1);
            if ((!supported && !lowStepSupport) ||
                !EnvironmentSurfaceQuery::FindPlatformTopSurface(box, minY, maxY, surface))
            {
                continue;
            }
        }
        else if (platform.type == ColliderType::Cylinder)
        {
            const BoundingCylinder& cylinder = platform.cylinder;
            if (!EnvironmentSurfaceQuery::HasCylinderSupport(
                cylinder,
                m_Position,
                sampleRadius,
                kMinimumCylinderSupportSamples) ||
                !EnvironmentSurfaceQuery::FindCylinderTopSurface(cylinder, minY, maxY, surface))
            {
                continue;
            }
        }
        else
        {
            continue;
        }

        if (surface.Height > outHeight)
        {
            outHeight = surface.Height;
            found = true;
        }
    }
    return found;
}

// 斜面の足元が接地可能か判定し、接地可能な場合は段差の上に移動する。
bool CharacterMovementComponent::MovementStep::FindWalkableRampGround(float minY, float maxY, float& outHeight) const
{
    bool found = false;
    outHeight = -std::numeric_limits<float>::max();
    const float sampleRadius = BuildCapsuleAt(m_Position).Radius;
    for (const RampCollider& ramp : m_Collision.Ramps)
    {
        EnvironmentSurfaceQuery::SurfaceHit footSupport{};
        if (!EnvironmentSurfaceQuery::FindRampFootSupport(
            ramp,
            m_Position,
            sampleRadius,
            kMinimumFootSupportSamples,
            footSupport))
        {
            continue;
        }

        EnvironmentSurfaceQuery::SurfaceHit surface{};
        if (!EnvironmentSurfaceQuery::FindRampSupportSurface(ramp, m_Position, surface) ||
            surface.Normal.y < kSteepSlopeNormalY)
        {
            continue;
        }

        if (surface.Height >= minY && surface.Height <= maxY && surface.Height > outHeight)
        {
            outHeight = surface.Height;
            found = true;
        }
    }
    return found;
}

// 足元の段差を登れるか判定し、登れる場合は段差の上に移動する。
bool CharacterMovementComponent::MovementStep::TryStepMovement(const Vector3& startPosition, bool hadWallContact)
{
    const Vector3 horizontalDestination = m_Position;
    const float minY = startPosition.y - kMaxStepHeight - kCollisionSkinWidth;
    const float maxY = startPosition.y + kMaxStepHeight + kCollisionSkinWidth;
    float terrainHeight = 0.0f;
    float platformHeight = 0.0f;
    const bool hasTerrain = FindTerrainGround(minY, maxY, terrainHeight);
    const bool hasPlatform = FindPlatformGround(minY, maxY, platformHeight);
    if (!hasTerrain && !hasPlatform)
    {
        return false;
    }

    float groundHeight = hasTerrain ? terrainHeight : platformHeight;

    if (hasPlatform && platformHeight > groundHeight)
    {
        groundHeight = platformHeight;
    }

    const float stepDelta = groundHeight - startPosition.y;
    if (std::abs(stepDelta) > kMaxStepHeight + kCollisionSkinWidth ||
        (hadWallContact && stepDelta <= kCollisionSkinWidth))
    {
        return false;
    }

    m_Position.y = groundHeight;
    CollisionContact contact{};
    if (FindWallContact(BuildCapsuleAt(m_Position), Vector3::Zero, contact) ||
        (stepDelta > kCollisionSkinWidth && FindCeilingContact(BuildCapsuleAt(m_Position), contact)))
    {
        m_Position = horizontalDestination;
        return false;
    }

    m_Velocity.y = 0.0f;
    m_IsGrounded = true;

    return true;
}

// 水平方向の移動を解決する。壁にぶつかった場合は、壁に沿って滑るように移動する。
void CharacterMovementComponent::MovementStep::ResolveHorizontalMovement(Vector3& velocity, float deltaTime)
{
    const Vector3 horizontalDisplacement = Vector3(velocity.x, 0.0f, velocity.z) * deltaTime;
    if (horizontalDisplacement.LengthSquared() <= 1.0e-6f)
    {
        return;
    }

    const Vector3 startPosition = m_Position;
    const BoundingCapsule startCapsule = BuildCapsuleAt(startPosition);
    m_Position += horizontalDisplacement;
    CollisionContact contact{};
    const bool hasWallContact = FindWallContact(startCapsule, horizontalDisplacement, contact);
    if (m_IsGrounded && TryStepMovement(startPosition, hasWallContact))
    {
        return;
    }
    if (!hasWallContact)
    {
        return;
    }

    Vector3 wallNormal(contact.Normal.x, 0.0f, contact.Normal.z);
    if (wallNormal.LengthSquared() <= 1.0e-6f)
    {
        return;
    }
    wallNormal.Normalize();

    Vector3 slideVelocity(velocity.x, 0.0f, velocity.z);
    const float intoWall = slideVelocity.Dot(wallNormal);
    if (intoWall < 0.0f)
    {
        slideVelocity -= wallNormal * intoWall;
    }

    velocity.x = slideVelocity.x;
    velocity.z = slideVelocity.z;
    const Vector3 slideDisplacement = slideVelocity * deltaTime;
    m_Position = startPosition + slideDisplacement;
    if (FindWallContact(startCapsule, slideDisplacement, contact))
    {
        wallNormal = Vector3(contact.Normal.x, 0.0f, contact.Normal.z);
        if (wallNormal.LengthSquared() > 1.0e-6f)
        {
            wallNormal.Normalize();
            m_Position += wallNormal * (contact.PenetrationDepth + kCollisionSkinWidth);
            const float remainingIntoWall = velocity.Dot(wallNormal);
            if (remainingIntoWall < 0.0f)
                velocity -= wallNormal * remainingIntoWall;
        }
    }
}

void CharacterMovementComponent::MovementStep::ResolveVerticalMovement(Vector3& velocity, float deltaTime)
{
    const float previousY = m_Position.y;
    const bool wasGrounded = m_IsGrounded;
    m_IsGrounded = false;
    m_Position.y += velocity.y * deltaTime;

    CollisionContact contact{};
    if (velocity.y > 0.0f && FindCeilingContact(BuildCapsuleAt(m_Position), contact))
    {

        m_Position.y += (contact.PenetrationDepth + kCollisionSkinWidth) / contact.Normal.y;
        velocity.y = 0.0f;
    }

    if (FindWallContact(BuildCapsuleAt(m_Position), Vector3::Zero, contact))
    {
        Vector3 wallNormal(contact.Normal.x, 0.0f, contact.Normal.z);
        if (wallNormal.LengthSquared() > 1.0e-6f)
        {
            wallNormal.Normalize();
            m_Position += wallNormal * (contact.PenetrationDepth + kCollisionSkinWidth);
            const float intoWall = velocity.Dot(wallNormal);
            if (intoWall < 0.0f)
                velocity -= wallNormal * intoWall;
        }
    }

    if (velocity.y <= 0.0f)
    {
        float terrainHeight = 0.0f;
        float platformHeight = 0.0f;
        float rampHeight = 0.0f;
        const bool hasTerrain = FindTerrainGround(m_Position.y - 0.02f, previousY + 0.05f, terrainHeight);
        const bool hasPlatform = FindPlatformGround(m_Position.y - 0.02f, previousY + 0.05f, platformHeight);

        const float rampMinY = m_Position.y - (wasGrounded ? kRampFollowDistance : 0.02f);
        const float rampMaxY = previousY + (wasGrounded ? kRampFollowDistance : 0.05f);
        const bool hasRamp = FindWalkableRampGround(rampMinY, rampMaxY, rampHeight);

        if (hasTerrain || hasPlatform || hasRamp)
        {
            //float groundHeight = (hasTerrain) ? terrainHeight : -std::numeric_limits<float>::max();
            float groundHeight = terrainHeight;

            if (hasPlatform && platformHeight > groundHeight)
            {
                groundHeight = platformHeight;
            }
            if (hasRamp && rampHeight > groundHeight)
            {
                groundHeight = rampHeight;
            }
            m_Position.y = groundHeight;
            velocity.y = 0.0f;
            m_IsGrounded = true;
        }
    }
}

// 足元の段差を登れるか判定し、登れる場合は段差の上に移動する。
void CharacterMovementComponent::MovementStep::UpdateGroundProbe() 
{
    if (m_IsGrounded || m_Velocity.y > 0.0f)
    {
        return;
    }

    float terrainHeight = 0.0f;
    float platformHeight = 0.0f;
    float rampHeight = 0.0f;
    const bool hasTerrain = FindTerrainGround(
        m_Position.y - kGroundProbeDistance,
        m_Position.y + kGroundProbeDistance,
        terrainHeight);
    const bool hasPlatform =
        FindPlatformGround(m_Position.y - kGroundProbeDistance, m_Position.y + kGroundProbeDistance, platformHeight);
    const bool hasRamp = FindWalkableRampGround(
        m_Position.y - kGroundProbeDistance,
        m_Position.y + kGroundProbeDistance,
        rampHeight);
    if (hasTerrain || hasPlatform || hasRamp)
    {
        float groundHeight = hasTerrain ? terrainHeight : -std::numeric_limits<float>::max();

        if (hasPlatform && platformHeight > groundHeight)
        {
            groundHeight = platformHeight;
        }
        if (hasRamp && rampHeight > groundHeight)
        {
            groundHeight = rampHeight;
        }
        m_Position.y = groundHeight;
        m_IsGrounded = true;
        m_Velocity.y = 0.0f;
    }
}

void CharacterMovementComponent::MovementStep::ApplySteepRampSlide(float deltaTime)
{
    m_SlopeSlideVelocity = Vector3::Zero;
    const float sampleRadius = BuildCapsuleAt(m_Position).Radius;
    for (const RampCollider& ramp : m_Collision.Ramps)
    {
        EnvironmentSurfaceQuery::SurfaceHit surface{};
        if (!EnvironmentSurfaceQuery::FindRampFootSupport(ramp, m_Position, sampleRadius, kMinimumFootSupportSamples, surface) ||
                                                            surface.Normal.y >= kSteepSlopeNormalY)
        {
            continue;
        }

        if (std::abs(m_Position.y - surface.Height) > 0.30f)
        {
            continue;
        }

        Vector3 slideDirection = Vector3::Down - surface.Normal * Vector3::Down.Dot(surface.Normal);
        if (slideDirection.LengthSquared() > 1.0e-6f)
        {
            slideDirection.Normalize();
            m_SlopeSlideVelocity = slideDirection * kSteepSlopeSlideSpeed;
            // 斜面滑りも速度から解算し、壁・床を直接通り抜けないようにする。
            m_IsGrounded = false;
            ResolveHorizontalMovement(m_SlopeSlideVelocity, deltaTime);
            ResolveVerticalMovement(m_SlopeSlideVelocity, deltaTime);
        }
        m_IsGrounded = false;
        return;
    }
}

bool CharacterMovementComponent::SetSettings(const Settings& settings)
{
    if (!std::isfinite(settings.Gravity) || settings.Gravity > 0.0f ||
        !std::isfinite(settings.JumpVelocity) || settings.JumpVelocity < 0.0f ||
        !std::isfinite(settings.BodyPushWeight) || settings.BodyPushWeight < 0.0f)
        return false;
    m_Settings = settings;
    return true;
}

Vector3 CharacterMovementComponent::ConstrainBodyPush(const Transform& transform, const StageCollisionData& collision, const Vector3& displacement) const
{
    MovementStep step{transform.GetPosition(), transform.GetScale(), m_LocalBounds, collision, Vector3::Zero, m_IsGrounded};
    Vector3 horizontal(displacement.x, 0.0f, displacement.z);
    const float distance = horizontal.Length();
    if (!std::isfinite(distance) || distance <= 1.0e-6f) return Vector3::Zero;
    // 一回の補正も半径より小さく刻み、壁を飛び越えないようにする。
    const float stepLength = std::max(step.BuildCapsuleAt(step.m_Position).Radius * 0.5f, 0.01f);
    const int steps = std::clamp(static_cast<int>(std::ceil(std::min(distance / stepLength, 64.0f))), 1, 64);
    const Vector3 increment = horizontal * (std::min(distance, stepLength * 64.0f) / distance / static_cast<float>(steps));
    for (int index = 0; index < steps; ++index)
    {
        Vector3 velocity = increment;
        step.ResolveHorizontalMovement(velocity, 1.0f);
        if (m_IsGrounded)
        {
            // 通常移動と同じ斜面追従を使い、重力や動作時間は進めない。
            step.ResolveVerticalMovement(step.m_Velocity, 0.0f);
            step.UpdateGroundProbe();
        }
    }
    return step.m_Position - transform.GetPosition();
}

void CharacterMovementComponent::SyncBodyPosition(Transform& transform, const StageCollisionData& collision)
{
    MovementStep step{transform.GetPosition(), transform.GetScale(), m_LocalBounds, collision, m_Velocity, m_IsGrounded};
    if (m_IsGrounded)
    {
        step.ResolveVerticalMovement(step.m_Velocity, 0.0f);
        step.UpdateGroundProbe();
        m_IsGrounded = step.m_IsGrounded;
    }
    transform.SetPosition(step.m_Position);
    m_Capsule = step.BuildCapsuleAt(step.m_Position);
}

void CharacterMovementComponent::StartKnockback(const Vector3& velocity, float seconds)
{
    if (!std::isfinite(velocity.x) || !std::isfinite(velocity.y) || !std::isfinite(velocity.z) ||
        !std::isfinite(seconds) || seconds <= 0.0f) return;
    // 多段ヒットは加算せず、最後に受けた外力へ置き換える。
    m_KnockbackVelocity = velocity;
    m_KnockbackSeconds = seconds;
    m_KnockbackRemaining = seconds;
    m_KnockbackLaunchPending = velocity.y > 0.0f;
}

void CharacterMovementComponent::Update(
    Transform& transform,
    const StageCollisionData& collision,
    const Vector3& horizontalVelocity,
    bool jumpRequested,
    float deltaTime,
    std::optional<float> airJumpVelocity,
    bool allowLedgeFall,
    bool railAlignRequested,
    std::optional<float> verticalVelocity)
{
    m_LandedThisFrame = false;
    m_JumpedThisFrame = false;
    m_DoubleJumpedThisFrame = false;

    if (!std::isfinite(deltaTime) || deltaTime < 0.0f ||
        !std::isfinite(horizontalVelocity.x) || !std::isfinite(horizontalVelocity.z) ||
        (verticalVelocity && !std::isfinite(*verticalVelocity)))
        return;

    MovementStep step{transform.GetPosition(), 
                      transform.GetScale(), 
                      m_LocalBounds, 
                      collision,
                      Vector3(horizontalVelocity.x, m_Velocity.y, horizontalVelocity.z), // m_Velocity.y 
                      m_IsGrounded};

    // 出生直後・崖から離れた直後にも、現在の位置で接地を確認してからジャンプを判定する。
    step.m_IsGrounded = false;
    // 滞空中は近くの床へ吸着させない。被弾による外力は通常どおり優先する。
    if (IsKnockbackActive()) verticalVelocity.reset();
    const bool hovering = verticalVelocity && *verticalVelocity == 0.0f;
    if (verticalVelocity) step.m_Velocity.y = *verticalVelocity;
    if (!hovering) step.UpdateGroundProbe();
    const bool wasGrounded = step.m_IsGrounded;
    if (IsKnockbackActive())
    {
        jumpRequested = false;
        airJumpVelocity.reset();
        allowLedgeFall = true;
    }
    if (m_KnockbackLaunchPending && deltaTime > 0.0f)
    {
        step.m_Velocity.y = m_KnockbackVelocity.y;
        step.m_IsGrounded = false;
        m_KnockbackLaunchPending = false;
    }
    if (jumpRequested && wasGrounded)
    {
        step.m_Velocity.y = m_Settings.JumpVelocity;
        step.m_IsGrounded = false;
        m_JumpedThisFrame = true;
    }
    else if (!wasGrounded && airJumpVelocity && std::isfinite(*airJumpVelocity) && *airJumpVelocity > 0.0f)
    {
        // 二段ジャンプは現在の上下速度を初速へ置き換える。回数制限は動作側が判断する。
        step.m_Velocity.y = *airJumpVelocity;
        m_JumpedThisFrame = true;
        m_DoubleJumpedThisFrame = true;
    }
    if (m_JumpedThisFrame)
        m_JumpStartPosition = step.m_Position;
    if (deltaTime > 0.0f)
    {
        // 大きなフレーム時間でも壁・天井を抜けないよう、物理だけを小分けにする。
        const int steps = std::max(1, static_cast<int>(std::ceil(std::min(deltaTime, kMaximumFrameSeconds) / kPhysicsStepSeconds)));
        const float stepSeconds = std::min(deltaTime, kMaximumFrameSeconds) / static_cast<float>(steps);
        for (int index = 0; index < steps; ++index)
        {
            const Vector3 startPosition = step.m_Position;
            const bool preventLedgeFall = !allowLedgeFall && step.m_IsGrounded && step.m_Velocity.y <= 0.0f;
            // 動作の要求速度を各ステップで適用し、壁に向かう成分は衝突解算で除く。
            Vector3 requestedVelocity = horizontalVelocity;
            if (m_KnockbackRemaining > 0.0f)
            {
                const float activeSeconds = std::min(stepSeconds, m_KnockbackRemaining);
                const float nextRemaining = m_KnockbackRemaining - activeSeconds;
                const float averageWeight = (m_KnockbackRemaining + nextRemaining) * 0.5f / m_KnockbackSeconds;
                requestedVelocity = m_KnockbackVelocity * (averageWeight * activeSeconds / stepSeconds);
                m_KnockbackRemaining = nextRemaining;
            }
            else if (railAlignRequested)
            {
                // 回軌補正も速度として同じ衝突解算へ渡す。Transform を直接動かさない。
                requestedVelocity += CalculateAreaRailCorrection(step.m_Position, stepSeconds) / stepSeconds;
            }
            step.m_Velocity.x = requestedVelocity.x;
            step.m_Velocity.z = requestedVelocity.z;
            step.ResolveHorizontalMovement(step.m_Velocity, stepSeconds);
            if (verticalVelocity)
                step.m_Velocity.y = (step.m_IsGrounded) ? 0.0f : *verticalVelocity;
            else
                step.m_Velocity.y += m_Settings.Gravity * stepSeconds;
            if (!hovering)
            {
                step.ResolveVerticalMovement(step.m_Velocity, stepSeconds);
                step.ApplySteepRampSlide(stepSeconds);
                step.UpdateGroundProbe();
            }
            if (preventLedgeFall && step.m_IsGrounded)
            {
                Vector3 lookAheadDirection = step.m_Position - startPosition;
                lookAheadDirection.y = 0.0f;
                if (lookAheadDirection.LengthSquared() > 1.0e-6f)
                {
                    lookAheadDirection.Normalize();
                    MovementStep lookAheadStep = step;
                    lookAheadStep.m_Position += lookAheadDirection * kLedgeLookAheadDistance;
                    lookAheadStep.m_IsGrounded = false;
                    lookAheadStep.m_Velocity.y = 0.0f;
                    lookAheadStep.UpdateGroundProbe();
                    step.m_IsGrounded = lookAheadStep.m_IsGrounded;
                }
            }
            if (preventLedgeFall && !step.m_IsGrounded)
            {
                // 崖際の予測地点に地面がなければ、この小ステップを取り消す。
                step.m_Position = startPosition;
                step.m_Velocity = Vector3::Zero;
                step.m_SlopeSlideVelocity = Vector3::Zero;
                step.m_IsGrounded = true;
            }
        }
    }
    transform.SetPosition(step.m_Position);
    m_Capsule = step.BuildCapsuleAt(step.m_Position);
    m_Velocity = step.m_Velocity;
    m_SlopeSlideVelocity = step.m_SlopeSlideVelocity;
    // 出生時の初回接地は着地動作として扱わない。
    m_LandedThisFrame = m_HasPhysicsFrame && !m_IsGrounded && step.m_IsGrounded;
    m_HasPhysicsFrame = m_HasPhysicsFrame || deltaTime > 0.0f;
    m_IsGrounded = step.m_IsGrounded;
}

Vector3 CharacterMovementComponent::ConstrainAreaDirection(const Vector3& direction) const
{
    Vector3 horizontal{direction.x, 0.0f, direction.z};
    if (m_AreaSettings.Mode != AreaMovementMode::SideAxis && m_AreaSettings.Mode != AreaMovementMode::Rail)
        return horizontal;
    Vector3 axis = (m_AreaSettings.Mode == AreaMovementMode::Rail) ? m_AreaSettings.RailAxis : m_AreaSettings.MoveAxis;
    axis.y = 0.0f;
    if (axis.LengthSquared() <= 1.0e-6f) return Vector3::Zero;
    axis.Normalize();
    const float amount = horizontal.Dot(axis);
    if (std::abs(amount) <= 1.0e-6f) return Vector3::Zero;
    return axis * ((amount > 0.0f) ? 1.0f : -1.0f);
}

Vector3 CharacterMovementComponent::CalculateAreaRailCorrection(const Vector3& position, float deltaTime) const
{
    if (!m_AreaSettings.EnableRailAlign || deltaTime <= 0.0f) return Vector3::Zero;
    Vector3 axis = m_AreaSettings.RailAxis;
    axis.y = 0.0f;
    if (axis.LengthSquared() <= 1.0e-6f) return Vector3::Zero;
    axis.Normalize();
    const Vector3 offset = position - m_AreaSettings.RailPoint;
    Vector3 correction = m_AreaSettings.RailPoint + axis * offset.Dot(axis) - position;
    correction.y = 0.0f;
    return correction * (1.0f - std::exp(-m_AreaSettings.RailAlignSpeed * deltaTime));
}
