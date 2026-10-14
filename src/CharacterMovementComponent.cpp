#include "CharacterMovementComponent.h"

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
}

// V1 の接地・壁・斜面の解算。位置は一回の更新中だけここで計算し、最後に Transform へ戻す。
struct CharacterMovementComponent::MovementStep
{
    Vector3 m_Position;
    Vector3 m_Scale;
    const BoundingBoxAABB& m_LocalAABB;
    const StageCollisionData& m_Collision;
    float m_VerticalVelocity;
    bool m_IsGrounded;

    static constexpr float kGroundNormalThreshold = 0.707f;
    static constexpr float kGroundProbeDistance = 0.08f;
    static constexpr float kMaxStepHeight = 0.1f;
    static constexpr float kRampFollowDistance = 0.50f;
    static constexpr float kCollisionSkinWidth = 0.001f;
    static constexpr int kMinimumFootSupportSamples = 3;
    static constexpr int kMinimumCylinderSupportSamples = 1;
    static constexpr float kSteepSlopeNormalY = 0.42261827f;
    static constexpr float kSteepSlopeSlideSpeed = 4.0f;
    BoundingCapsule BuildCapsuleAt(const Vector3& position) const;
    bool FindWallContact(const BoundingCapsule& capsule, const Vector3& horizontalDisplacement,
                                                     CollisionContact& outContact) const;
    bool FindPlatformWallContact(const BoundingCapsule& capsule,
                                                             const Vector3& horizontalDisplacement,
                                                             CollisionContact& outContact) const;
    bool FindRampWallContact(const BoundingCapsule& capsule,
                                                         const Vector3& horizontalDisplacement,
                                                         CollisionContact& outContact) const;
    bool FindCeilingContact(const BoundingCapsule& capsule, CollisionContact& outContact) const;
    bool FindTerrainGround(float minY, float maxY, float& outHeight, Vector3& outNormal) const;
    bool FindPlatformGround(float minY, float maxY, float& outHeight) const;
    bool FindWalkableRampGround(float minY, float maxY, float& outHeight,
                                                            Vector3& outNormal) const;
    bool TryStepMovement(const Vector3& startPosition, bool hadWallContact);
    void ResolveHorizontalMovement(const Vector3& horizontalDisplacement);
    void ResolveVerticalMovement(float verticalDisplacement);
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

bool CharacterMovementComponent::MovementStep::FindWallContact(const BoundingCapsule& capsule, const Vector3& horizontalDisplacement,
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
    outContact = hasRamp && (!hasPlatform || rampContact.PenetrationDepth > platformContact.PenetrationDepth)
                     ? rampContact
                     : platformContact;
    return true;
}

bool CharacterMovementComponent::MovementStep::FindPlatformWallContact(const BoundingCapsule& capsule,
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
        const bool hasContact = horizontalDisplacement.LengthSquared() > 1.0e-6f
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
            horizontalDisplacement.LengthSquared() > 1.0e-6f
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

bool CharacterMovementComponent::MovementStep::FindRampWallContact(const BoundingCapsule& capsule,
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
            horizontalDisplacement.LengthSquared() > 1.0e-6f
                ? GetSweptCapsuleRampEntryContact(capsule, horizontalDisplacement, ramp, contact,
                                                  -kGroundNormalThreshold, kSteepSlopeNormalY)
                : GetCapsuleRampContact(capsule, ramp, contact, -kGroundNormalThreshold, kSteepSlopeNormalY);
        if (!hasContact)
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

bool CharacterMovementComponent::MovementStep::FindTerrainGround(float minY, float maxY, float& outHeight, Vector3& outNormal) const
{
    bool found = false;
    outHeight = -std::numeric_limits<float>::max();
    outNormal = Vector3::Zero;

    for (const QuadCollider& surface : m_Collision.WalkableSurfaces)
    {
        EnvironmentSurfaceQuery::SurfaceHit hit{};
        if (EnvironmentSurfaceQuery::FindTerrainSurface(surface, m_Position, minY, maxY, hit) && hit.Height > outHeight)
        {
            outHeight = hit.Height;
            outNormal = hit.Normal;
            found = true;
        }
    }
    return found;
}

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
            const bool supported = EnvironmentSurfaceQuery::HasPlatformSupport(box, m_Position, sampleRadius,
                kMinimumFootSupportSamples);
            // 小さい時間刻みでも低い段差を登れるよう、足先が届く高さだけ一地点の支持を認める。
            const float topHeight = box.WorldCenter.y + box.LengthY * 0.5f;
            const bool lowStepSupport = std::abs(topHeight - m_Position.y) <= kMaxStepHeight + kCollisionSkinWidth &&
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
            if (!EnvironmentSurfaceQuery::HasCylinderSupport(cylinder, m_Position, sampleRadius,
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

bool CharacterMovementComponent::MovementStep::FindWalkableRampGround(float minY, float maxY, float& outHeight,
                                                        Vector3& outNormal) const
{
    bool found = false;
    outHeight = -std::numeric_limits<float>::max();
    outNormal = Vector3::Zero;
    const float sampleRadius = BuildCapsuleAt(m_Position).Radius;
    for (const RampCollider& ramp : m_Collision.Ramps)
    {
        EnvironmentSurfaceQuery::SurfaceHit footSupport{};
        if (!EnvironmentSurfaceQuery::FindRampFootSupport(ramp, m_Position, sampleRadius, kMinimumFootSupportSamples,
                                                          footSupport))
        {
            continue;
        }

        EnvironmentSurfaceQuery::SurfaceHit surface{};
        if (!EnvironmentSurfaceQuery::FindRampSupportSurface(ramp, m_Position, surface) ||
            surface.Normal.y <= kSteepSlopeNormalY)
        {
            continue;
        }

        if (surface.Height >= minY && surface.Height <= maxY && surface.Height > outHeight)
        {
            outHeight = surface.Height;
            outNormal = surface.Normal;
            found = true;
        }
    }
    return found;
}

bool CharacterMovementComponent::MovementStep::TryStepMovement(const Vector3& startPosition, bool hadWallContact)
{
    const Vector3 horizontalDestination = m_Position;
    const float minY = startPosition.y - kMaxStepHeight - kCollisionSkinWidth;
    const float maxY = startPosition.y + kMaxStepHeight + kCollisionSkinWidth;
    float terrainHeight = 0.0f;
    float platformHeight = 0.0f;
    Vector3 terrainNormal = Vector3::Up;
    const bool hasTerrain = FindTerrainGround(minY, maxY, terrainHeight, terrainNormal);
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

    m_VerticalVelocity = 0.0f;
    m_IsGrounded = true;

    return true;
}

void CharacterMovementComponent::MovementStep::ResolveHorizontalMovement(const Vector3& horizontalDisplacement)
{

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

    Vector3 slideDisplacement = horizontalDisplacement;
    const float intoWall = slideDisplacement.Dot(wallNormal);
    if (intoWall < 0.0f)
    {
        slideDisplacement -= wallNormal * intoWall;
    }

    m_Position = startPosition + slideDisplacement;
    if (FindWallContact(startCapsule, slideDisplacement, contact))
    {
        wallNormal = Vector3(contact.Normal.x, 0.0f, contact.Normal.z);
        if (wallNormal.LengthSquared() > 1.0e-6f)
        {
            wallNormal.Normalize();
            m_Position += wallNormal * (contact.PenetrationDepth + kCollisionSkinWidth);
        }
    }
}

void CharacterMovementComponent::MovementStep::ResolveVerticalMovement(float verticalDisplacement)
{
    const float previousY = m_Position.y;
    const bool wasGrounded = m_IsGrounded;
    m_IsGrounded = false;
    m_Position.y += verticalDisplacement;

    CollisionContact contact{};
    if (m_VerticalVelocity > 0.0f && FindCeilingContact(BuildCapsuleAt(m_Position), contact))
    {

        m_Position.y += (contact.PenetrationDepth + kCollisionSkinWidth) / contact.Normal.y;
        m_VerticalVelocity = 0.0f;
    }

    if (FindWallContact(BuildCapsuleAt(m_Position), Vector3::Zero, contact))
    {
        Vector3 wallNormal(contact.Normal.x, 0.0f, contact.Normal.z);
        if (wallNormal.LengthSquared() > 1.0e-6f)
        {
            wallNormal.Normalize();
            m_Position += wallNormal * (contact.PenetrationDepth + kCollisionSkinWidth);
        }
    }

    if (m_VerticalVelocity <= 0.0f)
    {
        float terrainHeight = 0.0f;
        float platformHeight = 0.0f;
        float rampHeight = 0.0f;
        Vector3 terrainNormal = Vector3::Zero;
        Vector3 rampNormal = Vector3::Zero;
        const bool hasTerrain =
            FindTerrainGround(m_Position.y - 0.02f, previousY + 0.05f, terrainHeight, terrainNormal);
        const bool hasPlatform = FindPlatformGround(m_Position.y - 0.02f, previousY + 0.05f, platformHeight);

        const float rampMinY = m_Position.y - (wasGrounded ? kRampFollowDistance : 0.02f);
        const float rampMaxY = previousY + (wasGrounded ? kRampFollowDistance : 0.05f);
        const bool hasRamp = FindWalkableRampGround(rampMinY, rampMaxY, rampHeight, rampNormal);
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
            m_VerticalVelocity = 0.0f;
            m_IsGrounded = true;
        }
    }
}

void CharacterMovementComponent::MovementStep::UpdateGroundProbe()
{
    if (m_IsGrounded || m_VerticalVelocity > 0.0f)
    {
        return;
    }

    float terrainHeight = 0.0f;
    float platformHeight = 0.0f;
    float rampHeight = 0.0f;
    Vector3 terrainNormal = Vector3::Zero;
    Vector3 rampNormal = Vector3::Zero;
    const bool hasTerrain = FindTerrainGround(m_Position.y - kGroundProbeDistance, m_Position.y + kGroundProbeDistance,
                                              terrainHeight, terrainNormal);
    const bool hasPlatform =
        FindPlatformGround(m_Position.y - kGroundProbeDistance, m_Position.y + kGroundProbeDistance, platformHeight);
    const bool hasRamp = FindWalkableRampGround(m_Position.y - kGroundProbeDistance,
                                                m_Position.y + kGroundProbeDistance, rampHeight, rampNormal);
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
        m_VerticalVelocity = 0.0f;
    }
}

void CharacterMovementComponent::MovementStep::ApplySteepRampSlide(float deltaTime)
{
    const float sampleRadius = BuildCapsuleAt(m_Position).Radius;
    for (const RampCollider& ramp : m_Collision.Ramps)
    {
        EnvironmentSurfaceQuery::SurfaceHit surface{};
        if (!EnvironmentSurfaceQuery::FindRampFootSupport(ramp, m_Position, sampleRadius, kMinimumFootSupportSamples,
                                                          surface) ||
            surface.Normal.y > kSteepSlopeNormalY)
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
            m_Position += slideDirection * kSteepSlopeSlideSpeed * std::max(deltaTime, 0.0f);
        }
        m_IsGrounded = false;
        return;
    }
}

bool CharacterMovementComponent::SetSettings(const Settings& settings)
{
    if (!std::isfinite(settings.Gravity) || settings.Gravity > 0.0f ||
        !std::isfinite(settings.JumpVelocity) || settings.JumpVelocity < 0.0f)
        return false;
    m_Settings = settings;
    return true;
}

void CharacterMovementComponent::Update(Transform& transform, const StageCollisionData& collision,
    const Vector3& horizontalDisplacement, bool jumpRequested, float deltaTime,
    std::optional<float> airJumpVelocity)
{
    m_LandedThisFrame = false;
    m_JumpedThisFrame = false;
    m_DoubleJumpedThisFrame = false;
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f)
        return;
    MovementStep step{transform.GetPosition(), transform.GetScale(), m_LocalBounds, collision,
        m_VerticalVelocity, m_IsGrounded};
    // 出生直後・崖から離れた直後にも、現在の位置で接地を確認してからジャンプを判定する。
    step.m_IsGrounded = false;
    step.UpdateGroundProbe();
    const bool wasGrounded = step.m_IsGrounded;
    if (jumpRequested && wasGrounded)
    {
        step.m_VerticalVelocity = m_Settings.JumpVelocity;
        step.m_IsGrounded = false;
        m_JumpedThisFrame = true;
    }
    else if (!wasGrounded && airJumpVelocity && std::isfinite(*airJumpVelocity) && *airJumpVelocity > 0.0f)
    {
        // 二段ジャンプは現在の上下速度を初速へ置き換える。回数制限は動作側が判断する。
        step.m_VerticalVelocity = *airJumpVelocity;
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
        const Vector3 stepMove = horizontalDisplacement * (stepSeconds / deltaTime);
        for (int index = 0; index < steps; ++index)
        {
            step.ResolveHorizontalMovement(stepMove);
            step.m_VerticalVelocity += m_Settings.Gravity * stepSeconds;
            step.ResolveVerticalMovement(step.m_VerticalVelocity * stepSeconds);
            step.ApplySteepRampSlide(stepSeconds);
            step.UpdateGroundProbe();
        }
    }
    transform.SetPosition(step.m_Position);
    m_Capsule = step.BuildCapsuleAt(step.m_Position);
    m_VerticalVelocity = step.m_VerticalVelocity;
    // 出生時の初回接地は着地動作として扱わない。
    m_LandedThisFrame = m_HasPhysicsFrame && !m_IsGrounded && step.m_IsGrounded;
    m_HasPhysicsFrame = m_HasPhysicsFrame || deltaTime > 0.0f;
    m_IsGrounded = step.m_IsGrounded;
}
