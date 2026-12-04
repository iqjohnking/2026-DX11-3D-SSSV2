#include "Object/Character/CharacterMovementComponent.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include "Collision/EnvironmentSurfaceQuery.h"
#include "Collision/StageCollisionData.h"

#include "Object/Transform.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr float kMaximumFrameSeconds = 0.25f;
    constexpr float kPhysicsStepSeconds = 1.0f / 120.0f;
    constexpr float kLedgeLookAheadDistance = 0.15f;

    constexpr float kRailNodeTolerance = 0.0011f;

    Vector3 Horizontal(Vector3 value)
    {
        value.y = 0.0f;
        return value;
    }

    struct RailPathLocation
    {
        std::size_t Segment = 0;
        Vector3 Position{};
    };

    RailPathLocation FindRailPathLocation(const std::vector<Vector3>& points, const Vector3& position)
    {
        RailPathLocation closest;
        float bestDistance = std::numeric_limits<float>::max();
        for (std::size_t i = 0; i + 1 < points.size(); ++i)
        {
            const Vector3 start = Horizontal(points[i]);
            const Vector3 edge = Horizontal(points[i + 1]) - start;
            const float progress = std::clamp((position - start).Dot(edge) / edge.LengthSquared(), 0.0f, 1.0f);
            const Vector3 candidate = start + edge * progress;
            const float distance = Horizontal(position - candidate).LengthSquared();
            if (distance < bestDistance)
            {
                closest = {i, candidate};
                bestDistance = distance;
            }
        }
        return closest;
    }

    std::size_t GetRailSegment(const std::vector<Vector3>& points, const RailPathLocation& location, bool isForward)
    {
        if (isForward && location.Segment + 2 < points.size() &&
            Horizontal(points[location.Segment + 1] - location.Position).Length() <= kRailNodeTolerance)
        {
            return location.Segment + 1;
        }
        if (!isForward && location.Segment > 0 &&
            Horizontal(points[location.Segment] - location.Position).Length() <= kRailNodeTolerance)
        {
            return location.Segment - 1;
        }
        return location.Segment;
    }

    // 候補の中で陥入が最も深い接触だけを保持する。
    struct DeepestContact
    {
        CollisionContact Contact{};
        float Penetration = -1.0f;
        bool IsFound = false;

        void Consider(const CollisionContact& contact)
        {
            if (contact.PenetrationDepth <= Penetration) return;

            Contact = contact;
            Penetration = contact.PenetrationDepth;
            IsFound = true;
        }
    };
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
    bool m_IsOnSteepSlope = false;
    Vector3 m_SteepSlopeNormal{};
    // 前回の上下解算からの水平移動距離。斜面の追従距離をこの距離から決める。
    float m_HorizontalTravel = 0.0f;

    static constexpr float kCeilingNormalThreshold = 0.707f; // cos(45°)。これより下を向く面は天井。
    static constexpr float kGroundProbeDistance = 0.08f; // 接地判定のための足元の高さ
    static constexpr float kCollisionSkinWidth = 0.001f; // 壁や天井の接触時に、キャラクターが少し押し出される距離
    static constexpr int kMinimumSupportSamples = 3; // 平台と斜面で共用する通常の最小支持点数。円柱は下の値を使う。
    static constexpr int kMinimumCylinderSupportSamples = 1;
    // cos(50度)。全種類の地面で共通の、歩ける最も急な面。これより急な面は壁、乗れば滑り落ちる。
    static constexpr float kWalkableNormalY = 0.64278761f;
    static constexpr float kWalkableSlopeTangent = 1.19175359f; // tan(50度)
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
    // 地表（Quad・高度場）の急斜面を、足元の点が面より下に入った分だけ水平の壁として返す。
    bool FindTerrainWallContact(
        const BoundingCapsule& capsule,
        const Vector3& horizontalDisplacement,
        CollisionContact& outContact) const;
    bool FindCeilingContact(const BoundingCapsule& capsule, CollisionContact& outContact) const;
    // 足場の検索は位置を引数で受け、移動中の状態（m_Position など）を読まない。別の地点も状態を変えずに調べられる。
    bool FindTerrainGround(const Vector3& position, float minY, float maxY, float& outHeight) const;
    bool FindPlatformGround(const Vector3& position, float minY, float maxY, float& outHeight) const;
    bool FindWalkableRampGround(const Vector3& position, float minY, float maxY, float& outHeight) const;
    // 高度場の下に立てる場所はないため上限を設けず、面より下にいれば面へ押し上げる。
    bool FindHeightfieldGround(const Vector3& position, float minY, float& outHeight) const;
    // 全種類の歩ける面の中で最も高い足場。高度場は上限なし。
    bool FindWalkableGround(const Vector3& position, float minY, float maxY, float& outHeight) const;
    // 歩けない急斜面の中で最も高い足場。高度場は上限なし。
    bool FindSteepGround(const Vector3& position, float minY, float maxY, float& outHeight, Vector3& outNormal) const;
    bool TryStepMovement(const Vector3& startPosition, bool isWallContactPreviouslyPresent);
    void ResolveHorizontalMovement(Vector3& velocity, float deltaTime);
    void ResolveHorizontalCollision(Vector3& velocity, float deltaTime);
    // 下向きの斜面（傾いた天井）へ横から入った時の処理。空中なら面の下へ押し下げ、床との間に挟まる時は壁として止める。
    void ResolveSlopedCeiling(const Vector3& startPosition, Vector3& velocity);
    void ResolveRailPath(const std::vector<Vector3>& points, bool isForward, float speed, float deltaTime);
    void ResolveVerticalMovement(Vector3& velocity, float deltaTime);
    void UpdateGroundProbe();
    // 高度を保つ間（空中回避など）も、歩ける面に足が埋まったら面の上へ持ち上げて接地にする。下へは追従しない。
    void LiftOntoWalkableGround();
    void ApplySteepSlide(float deltaTime);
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
    DeepestContact deepest;
    CollisionContact contact{};
    if (FindPlatformWallContact(capsule, horizontalDisplacement, contact)) deepest.Consider(contact);
    if (FindRampWallContact(capsule, horizontalDisplacement, contact)) deepest.Consider(contact);
    if (FindTerrainWallContact(capsule, horizontalDisplacement, contact)) deepest.Consider(contact);
    outContact = deepest.Contact;
    return deepest.IsFound;
}

bool CharacterMovementComponent::MovementStep::FindTerrainWallContact(
    const BoundingCapsule& capsule,
    const Vector3& horizontalDisplacement,
    CollisionContact& outContact) const
{
    const float footY = std::min(capsule.StartPoint.y, capsule.EndPoint.y) - capsule.Radius;
    const float topY = std::max(capsule.StartPoint.y, capsule.EndPoint.y) + capsule.Radius;
    const Vector3 foot(capsule.StartPoint.x + horizontalDisplacement.x, footY, capsule.StartPoint.z + horizontalDisplacement.z);
    DeepestContact deepest;
    const auto consider = [&](float height, const Vector3& normal)
    {
        const float horizontalLength = std::sqrt(normal.x * normal.x + normal.z * normal.z);
        if (normal.y >= kWalkableNormalY || height <= footY + kCollisionSkinWidth || horizontalLength <= 1.0e-6f) return;

        // 面の傾きに沿って、足元が面の上へ出るまでの水平距離。
        deepest.Consider({Vector3(normal.x, 0.0f, normal.z) / horizontalLength, (height - footY) * normal.y / horizontalLength});
    };
    for (const QuadCollider& surface : m_Collision.WalkableSurfaces)
    {
        EnvironmentSurfaceQuery::SurfaceHit hit{};
        if (EnvironmentSurfaceQuery::FindTerrainSurface(surface, foot, footY, topY, hit))
        {
            consider(hit.Height, hit.Normal);
        }
    }
    for (const HeightfieldCollider& field : m_Collision.Heightfields)
    {
        float height = 0.0f;
        Vector3 normal;
        if (FindHeightfieldSurface(field, foot, height, normal))
        {
            consider(height, normal);
        }
    }
    outContact = deepest.Contact;
    return deepest.IsFound;
}

bool CharacterMovementComponent::MovementStep::FindPlatformWallContact(
    const BoundingCapsule& capsule,
    const Vector3& horizontalDisplacement,
    CollisionContact& outContact) const
{
    const float capsuleBottomY = std::min(capsule.StartPoint.y, capsule.EndPoint.y) - capsule.Radius;
    const bool isSweeping = horizontalDisplacement.LengthSquared() > 1.0e-6f;
    DeepestContact deepest;
    for (const Collider& platform : m_Collision.Platforms)
    {
        // 足元が上面より上にある足場は、壁ではなく床として扱う。
        float platformTopY = 0.0f;
        if (platform.type == ColliderType::OBB)
        {
            const BoundingBoxOBB& box = platform.obb;
            const float height = std::abs(box.AxisX.y) * box.LengthX + std::abs(box.AxisY.y) * box.LengthY +
                std::abs(box.AxisZ.y) * box.LengthZ;
            platformTopY = box.WorldCenter.y + height * 0.5f;
        }
        else if (platform.type == ColliderType::Cylinder)
        {
            platformTopY = platform.cylinder.Center.y + platform.cylinder.Height * 0.5f;
        }
        else
        {
            continue;
        }
        if (capsuleBottomY >= platformTopY - kCollisionSkinWidth)
        {
            continue;
        }

        CollisionContact contact{};
        bool hasContact = false;
        if (platform.type == ColliderType::OBB)
        {
            hasContact = isSweeping
                ? GetSweptCapsuleOBBEntryContact(capsule, horizontalDisplacement, platform.obb, contact)
                : GetCapsuleOBBContact(capsule, platform.obb, contact);
        }
        else
        {
            hasContact = isSweeping
                ? GetSweptCapsuleCylinderEntryContact(capsule, horizontalDisplacement, platform.cylinder, contact)
                : GetCapsuleCylinderContact(capsule, platform.cylinder, contact);
        }
        if (hasContact && contact.Normal.y < kWalkableNormalY && contact.Normal.y > -kCeilingNormalThreshold)
        {
            deepest.Consider(contact);
        }
    }
    outContact = deepest.Contact;
    return deepest.IsFound;
}

bool CharacterMovementComponent::MovementStep::FindRampWallContact(
    const BoundingCapsule& capsule,
    const Vector3& horizontalDisplacement,
    CollisionContact& outContact) const
{
    const float footY = std::min(capsule.StartPoint.y, capsule.EndPoint.y) - capsule.Radius;
    const Vector3 foot(capsule.StartPoint.x + horizontalDisplacement.x, footY, capsule.StartPoint.z + horizontalDisplacement.z);
    DeepestContact deepest;
    for (const RampCollider& ramp : m_Collision.Ramps)
    {
        float maxFaceNormalY = kWalkableNormalY;
        EnvironmentSurfaceQuery::SurfaceHit support{};
        if (m_IsOnSteepSlope &&
            EnvironmentSurfaceQuery::FindRampSupportBySamples(ramp, foot, capsule.Radius, kMinimumSupportSamples, support) &&
            support.Normal.y > 1.0e-6f && support.Normal.y < kWalkableNormalY)
        {
            // 滑っている急斜面の面は膠囊ではなく足元の点で判定する。足を面に付けても下端の球の陥入で押し出されない。
            maxFaceNormalY = support.Normal.y - 1.0e-3f;
            const float horizontalLength = std::sqrt(support.Normal.x * support.Normal.x + support.Normal.z * support.Normal.z);
            if (support.Height > footY + kCollisionSkinWidth && horizontalLength > 1.0e-6f)
            {
                deepest.Consider({Vector3(support.Normal.x, 0.0f, support.Normal.z) / horizontalLength,
                    (support.Height - footY) * support.Normal.y / horizontalLength});
            }
        }

        CollisionContact contact{};
        const bool hasContact =
            (horizontalDisplacement.LengthSquared() > 1.0e-6f)
                ? GetSweptCapsuleRampEntryContact(
                    capsule,
                    horizontalDisplacement,
                    ramp,
                    contact,
                    -kCeilingNormalThreshold,
                    maxFaceNormalY)
                : GetCapsuleRampContact(capsule, ramp, contact, -kCeilingNormalThreshold, maxFaceNormalY);
        if (hasContact && contact.Normal.y >= -kCeilingNormalThreshold && contact.Normal.y < maxFaceNormalY)
        {
            deepest.Consider(contact);
        }
    }
    outContact = deepest.Contact;
    return deepest.IsFound;
}

// 天井との接触を判定する。天井の接触は、キャラクターが上方向に移動している場合のみ判定する。
bool CharacterMovementComponent::MovementStep::FindCeilingContact(const BoundingCapsule& capsule, CollisionContact& outContact) const
{
    DeepestContact deepest;
    for (const Collider& platform : m_Collision.Platforms)
    {
        CollisionContact contact{};
        bool hasContact = false;
        if (platform.type == ColliderType::OBB)
        {
            hasContact = GetCapsuleOBBContact(capsule, platform.obb, contact);
        }
        else if (platform.type == ColliderType::Cylinder)
        {
            hasContact = GetCapsuleCylinderContact(capsule, platform.cylinder, contact);
        }
        if (hasContact && contact.Normal.y <= -kCeilingNormalThreshold)
        {
            deepest.Consider(contact);
        }
    }

    for (const RampCollider& ramp : m_Collision.Ramps)
    {
        CollisionContact contact{};
        if (GetCapsuleRampContact(capsule, ramp, contact, -1.0f, -kCeilingNormalThreshold) &&
            contact.Normal.y <= -kCeilingNormalThreshold)
        {
            deepest.Consider(contact);
        }
    }

    outContact = deepest.Contact;
    return deepest.IsFound;
}

bool CharacterMovementComponent::MovementStep::FindTerrainGround(const Vector3& position, float minY, float maxY, float& outHeight) const
{
    bool isFound = false;
    outHeight = -std::numeric_limits<float>::max();

    for (const QuadCollider& surface : m_Collision.WalkableSurfaces)
    {
        EnvironmentSurfaceQuery::SurfaceHit hit{};
        if (EnvironmentSurfaceQuery::FindTerrainSurface(surface, position, minY, maxY, hit) &&
            hit.Normal.y >= kWalkableNormalY && hit.Height > outHeight)
        {
            outHeight = hit.Height;
            isFound = true;
        }
    }
    return isFound;
}

bool CharacterMovementComponent::MovementStep::FindHeightfieldGround(const Vector3& position, float minY, float& outHeight) const
{
    bool isFound = false;
    outHeight = -std::numeric_limits<float>::max();
    for (const HeightfieldCollider& field : m_Collision.Heightfields)
    {
        float height = 0.0f;
        Vector3 normal;
        if (FindHeightfieldSurface(field, position, height, normal) && normal.y >= kWalkableNormalY &&
            height >= minY && height > outHeight)
        {
            outHeight = height;
            isFound = true;
        }
    }
    return isFound;
}

bool CharacterMovementComponent::MovementStep::FindWalkableGround(const Vector3& position, float minY, float maxY, float& outHeight) const
{
    outHeight = -std::numeric_limits<float>::max();
    float height = 0.0f;
    if (FindTerrainGround(position, minY, maxY, height)) outHeight = std::max(outHeight, height);
    if (FindPlatformGround(position, minY, maxY, height)) outHeight = std::max(outHeight, height);
    if (FindWalkableRampGround(position, minY, maxY, height)) outHeight = std::max(outHeight, height);
    if (FindHeightfieldGround(position, minY, height)) outHeight = std::max(outHeight, height);
    return outHeight >= minY;
}

void CharacterMovementComponent::MovementStep::LiftOntoWalkableGround()
{
    // この間の水平移動で、歩ける最も急な坂を上った分までだけ持ち上げる。
    const float maxY = m_Position.y + m_HorizontalTravel * kWalkableSlopeTangent + 0.05f;
    m_HorizontalTravel = 0.0f;
    float groundHeight = 0.0f;
    if (!FindWalkableGround(m_Position, m_Position.y, maxY, groundHeight))
    {
        return;
    }
    m_Position.y = groundHeight;
    m_Velocity.y = 0.0f;
    m_IsGrounded = true;
    m_IsOnSteepSlope = false;
}

bool CharacterMovementComponent::MovementStep::FindSteepGround(const Vector3& position, float minY, float maxY, float& outHeight, Vector3& outNormal) const
{
    bool isFound = false;
    outHeight = -std::numeric_limits<float>::max();
    const auto consider = [&](float height, const Vector3& normal)
    {
        if (normal.y > 1.0e-6f && normal.y < kWalkableNormalY && height > outHeight)
        {
            outHeight = height;
            outNormal = normal;
            isFound = true;
        }
    };
    const float radius = BuildCapsuleAt(position).Radius;
    for (const RampCollider& ramp : m_Collision.Ramps)
    {
        EnvironmentSurfaceQuery::SurfaceHit surface{};
        if (!EnvironmentSurfaceQuery::FindRampSupportBySamples(ramp, position, radius, kMinimumSupportSamples, surface) ||
            surface.Normal.y <= 1.0e-6f)
        {
            continue;
        }
        if (surface.Height >= minY && surface.Height <= maxY)
        {
            consider(surface.Height, surface.Normal);
        }
    }
    for (const QuadCollider& surface : m_Collision.WalkableSurfaces)
    {
        EnvironmentSurfaceQuery::SurfaceHit hit{};
        if (EnvironmentSurfaceQuery::FindTerrainSurface(surface, position, minY, maxY, hit))
        {
            consider(hit.Height, hit.Normal);
        }
    }
    for (const HeightfieldCollider& field : m_Collision.Heightfields)
    {
        float height = 0.0f;
        Vector3 normal;
        if (FindHeightfieldSurface(field, position, height, normal) && height >= minY)
        {
            consider(height, normal);
        }
    }
    return isFound;
}

// 足元の段差を登れるか判定し、登れる場合は段差の上に移動する。
bool CharacterMovementComponent::MovementStep::FindPlatformGround(const Vector3& position, float minY, float maxY, float& outHeight) const
{
    bool isFound = false;
    outHeight = -std::numeric_limits<float>::max();
    const float sampleRadius = BuildCapsuleAt(position).Radius;
    for (const Collider& platform : m_Collision.Platforms)
    {
        EnvironmentSurfaceQuery::SurfaceHit surface{};
        if (platform.type == ColliderType::OBB)
        {
            const BoundingBoxOBB& box = platform.obb;
            // 屋根などの斜面に覆われた上面は、そこに立てないので支持に数えない。
            if (!EnvironmentSurfaceQuery::FindPlatformSupportBySamples(
                box, position, sampleRadius, kMinimumSupportSamples, surface, m_Collision.Ramps))
            {
                // 小さい時間刻みでも低い段差を登れるよう、足先が届く高さだけ一地点の支持を認める。
                if (!EnvironmentSurfaceQuery::FindPlatformSupportBySamples(box, position, sampleRadius, 1, surface, m_Collision.Ramps) ||
                    std::abs(surface.Height - position.y) > kMaxStepHeight + kCollisionSkinWidth)
                {
                    continue;
                }
            }
            if (surface.Height < minY || surface.Height > maxY || surface.Normal.y < kWalkableNormalY)
            {
                continue;
            }
        }
        else if (platform.type == ColliderType::Cylinder)
        {
            const BoundingCylinder& cylinder = platform.cylinder;
            if (!EnvironmentSurfaceQuery::IsCylinderSupported(
                cylinder,
                position,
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
            isFound = true;
        }
    }
    return isFound;
}

// 斜面の足元が接地可能か判定し、接地可能な場合は段差の上に移動する。
bool CharacterMovementComponent::MovementStep::FindWalkableRampGround(const Vector3& position, float minY, float maxY, float& outHeight) const
{
    bool isFound = false;
    outHeight = -std::numeric_limits<float>::max();
    const float sampleRadius = BuildCapsuleAt(position).Radius;
    for (const RampCollider& ramp : m_Collision.Ramps)
    {
        EnvironmentSurfaceQuery::SurfaceHit footSupport{};
        if (!EnvironmentSurfaceQuery::FindRampSupportBySamples(
            ramp,
            position,
            sampleRadius,
            kMinimumSupportSamples,
            footSupport))
        {
            continue;
        }

        EnvironmentSurfaceQuery::SurfaceHit surface{};
        if (!EnvironmentSurfaceQuery::FindRampSupportSurface(ramp, position, surface) ||
            surface.Normal.y < kWalkableNormalY)
        {
            continue;
        }

        if (surface.Height >= minY && surface.Height <= maxY && surface.Height > outHeight)
        {
            outHeight = surface.Height;
            isFound = true;
        }
    }
    return isFound;
}

// 足元の段差を登れるか判定し、登れる場合は段差の上に移動する。
bool CharacterMovementComponent::MovementStep::TryStepMovement(const Vector3& startPosition, bool isWallContactPreviouslyPresent)
{
    const Vector3 horizontalDestination = m_Position;
    const float minY = startPosition.y - kMaxStepHeight - kCollisionSkinWidth;
    const float maxY = startPosition.y + kMaxStepHeight + kCollisionSkinWidth;
    // 斜面と高度場も含め、足元の候補を全種類から選ぶ。斜面上で低い足場へ引き下ろされないようにする。
    float groundHeight = 0.0f;
    if (!FindWalkableGround(m_Position, minY, maxY, groundHeight))
    {
        return false;
    }

    const float stepDelta = groundHeight - startPosition.y;
    if (std::abs(stepDelta) > kMaxStepHeight + kCollisionSkinWidth ||
        (isWallContactPreviouslyPresent && stepDelta <= kCollisionSkinWidth))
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

void CharacterMovementComponent::MovementStep::ResolveRailPath(
    const std::vector<Vector3>& points, bool isForward, float speed, float deltaTime)
{
    RailPathLocation location = FindRailPathLocation(points, m_Position);
    const std::size_t segment = GetRailSegment(points, location, isForward);
    std::size_t node = isForward ? segment + 1 : segment;
    float remaining = speed * deltaTime;
    Vector3 target = location.Position;
    while (remaining > kRailNodeTolerance)
    {
        // 軌道の外から入った時も、その場で座標を飛ばさず、移動量の範囲内で線へ寄せる。
        const Vector3 offset = Horizontal(target - m_Position);
        const float distance = offset.Length();
        if (distance > kRailNodeTolerance)
        {
            const float travel = std::min(distance, remaining);
            const Vector3 direction = offset / distance;
            const Vector3 destination = m_Position + direction * travel;
            m_Velocity.x = direction.x * speed;
            m_Velocity.z = direction.z * speed;
            ResolveHorizontalMovement(m_Velocity, travel / speed);
            if (Horizontal(destination - m_Position).Length() > kRailNodeTolerance)
            {
                return;
            }
            remaining -= travel;
            if (travel < distance) return;
        }
        else if (target == Horizontal(points[node]))
        {
            if ((isForward && node + 1 == points.size()) || (!isForward && node == 0))
            {
                m_Velocity.x = 0.0f;
                m_Velocity.z = 0.0f;
                return;
            }
            if (isForward)
            {
                ++node;
            }
            else
            {
                --node;
            }
        }
        target = Horizontal(points[node]);
    }
}

void CharacterMovementComponent::MovementStep::ResolveHorizontalMovement(Vector3& velocity, float deltaTime)
{
    const Vector3 startPosition = m_Position;
    ResolveHorizontalCollision(velocity, deltaTime);
    ResolveSlopedCeiling(startPosition, velocity);
    m_HorizontalTravel += Horizontal(m_Position - startPosition).Length();
}

void CharacterMovementComponent::MovementStep::ResolveSlopedCeiling(const Vector3& startPosition, Vector3& velocity)
{
    CollisionContact contact{};
    // 天井に触れているだけ（低い通路など）は押し出さない。
    if (Horizontal(m_Position - startPosition).LengthSquared() <= 1.0e-12f ||
        !FindCeilingContact(BuildCapsuleAt(m_Position), contact) ||
        contact.PenetrationDepth <= kCollisionSkinWidth)
    {
        return;
    }
    // 移動前から同じ深さ以上に埋まっていたなら、この移動で入ったのではないので動きを止めない。
    CollisionContact startContact{};
    if (FindCeilingContact(BuildCapsuleAt(startPosition), startContact) &&
        startContact.PenetrationDepth >= contact.PenetrationDepth)
    {
        return;
    }

    if (!m_IsGrounded)
    {
        // 法線方向の陥入を、真下へ下げる量に換算する。下げた足元と今の足元の間に床がなければ下げる。
        Vector3 lowered = m_Position;
        lowered.y -= (contact.PenetrationDepth + kCollisionSkinWidth) / -contact.Normal.y;
        float groundHeight = 0.0f;
        if (!FindWalkableGround(lowered, lowered.y + kCollisionSkinWidth, m_Position.y, groundHeight))
        {
            m_Position = lowered;
            return;
        }
    }

    // 接地中、または押し下げると床に埋まる時は、横移動を取り消して天井へ向かう速度を除く。
    m_Position = startPosition;
    Vector3 normal(contact.Normal.x, 0.0f, contact.Normal.z);
    if (normal.LengthSquared() <= 1.0e-6f)
    {
        return;
    }
    normal.Normalize();
    const float intoCeiling = velocity.x * normal.x + velocity.z * normal.z;
    if (intoCeiling < 0.0f)
    {
        velocity.x -= normal.x * intoCeiling;
        velocity.z -= normal.z * intoCeiling;
    }
}

// 水平方向の移動を解決する。壁にぶつかった場合は、壁に沿って滑るように移動する。
void CharacterMovementComponent::MovementStep::ResolveHorizontalCollision(Vector3& velocity, float deltaTime)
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
    const bool isWallContactPresent = FindWallContact(startCapsule, horizontalDisplacement, contact);
    if (m_IsGrounded && TryStepMovement(startPosition, isWallContactPresent))
    {
        return;
    }
    if (!isWallContactPresent)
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
            {
                velocity -= wallNormal * remainingIntoWall;
            }
        }
    }
}

void CharacterMovementComponent::MovementStep::ResolveVerticalMovement(Vector3& velocity, float deltaTime)
{
    const float previousY = m_Position.y;
    const bool isPreviouslySupported = m_IsGrounded || m_IsOnSteepSlope;
    // 足場にいた時は、この間の水平移動で歩ける最も急な坂を上り下りした分まで追従する。全種類の地面で共通。
    const float followDistance = isPreviouslySupported ? m_HorizontalTravel * kWalkableSlopeTangent : 0.0f;
    m_HorizontalTravel = 0.0f;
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
            {
                velocity -= wallNormal * intoWall;
            }
        }
    }

    // 壁の判定までは前の滑落状態を使う（滑っている面を足元の点で判定するため）。
    m_IsOnSteepSlope = false;
    if (velocity.y <= 0.0f)
    {
        const float minY = m_Position.y - followDistance - 0.02f;
        const float maxY = previousY + followDistance + 0.05f;
        float groundHeight = 0.0f;
        if (!FindWalkableGround(m_Position, minY, maxY, groundHeight))
        {
            groundHeight = -std::numeric_limits<float>::max();
        }

        // 歩ける面より高い急斜面に乗った時は、接地ではなく滑落として扱う。
        float height = 0.0f;
        Vector3 steepNormal;
        if (FindSteepGround(m_Position, minY, maxY, height, steepNormal) && height > groundHeight)
        {
            m_Position.y = height;
            velocity.y = 0.0f;
            m_IsOnSteepSlope = true;
            m_SteepSlopeNormal = steepNormal;
        }
        else if (groundHeight >= minY)
        {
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

    float groundHeight = 0.0f;
    if (FindWalkableGround(m_Position, m_Position.y - kGroundProbeDistance, m_Position.y + kGroundProbeDistance, groundHeight))
    {
        m_Position.y = groundHeight;
        m_IsGrounded = true;
        m_IsOnSteepSlope = false;
        m_Velocity.y = 0.0f;
    }
}

// 急斜面に乗っている間は重力で落とさず、斜面に沿った一定速度で下らせる。
void CharacterMovementComponent::MovementStep::ApplySteepSlide(float deltaTime)
{
    m_SlopeSlideVelocity = Vector3::Zero;
    if (!m_IsOnSteepSlope || deltaTime <= 0.0f)
    {
        return;
    }

    // 下向きから斜面の法線方向を除き、斜面に沿った下り方向を求める。
    Vector3 slideDirection = Vector3::Down - m_SteepSlopeNormal * Vector3::Down.Dot(m_SteepSlopeNormal);
    if (slideDirection.LengthSquared() <= 1.0e-6f)
    {
        return;
    }
    slideDirection.Normalize();
    const Vector3 slideVelocity = slideDirection * kSteepSlopeSlideSpeed;
    // 水平は壁に沿わせ、上下は通常の解算で次の足場（急斜面・歩ける面）へ載せ直す。
    Vector3 horizontalVelocity(slideVelocity.x, 0.0f, slideVelocity.z);
    ResolveHorizontalMovement(horizontalVelocity, deltaTime);
    Vector3 verticalVelocity(0.0f, slideVelocity.y, 0.0f);
    ResolveVerticalMovement(verticalVelocity, deltaTime);
    m_SlopeSlideVelocity = Vector3(horizontalVelocity.x, m_IsOnSteepSlope ? slideVelocity.y : 0.0f, horizontalVelocity.z);
}

bool CharacterMovementComponent::SetSettings(const Settings& settings)
{
    if (!std::isfinite(settings.Gravity) || settings.Gravity > 0.0f ||
        !std::isfinite(settings.JumpVelocity) || settings.JumpVelocity < 0.0f ||
        !std::isfinite(settings.BodyPushWeight) || settings.BodyPushWeight < 0.0f)
    {
        return false;
    }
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
        m_IsOnSteepSlope = step.m_IsOnSteepSlope;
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
    m_IsKnockbackLaunchPending = velocity.y > 0.0f;
}

void CharacterMovementComponent::StartLift(float height, float riseSeconds, float holdSeconds)
{
    if (!std::isfinite(height) || height <= 0.0f || !std::isfinite(riseSeconds) || riseSeconds <= 0.0f ||
        !std::isfinite(holdSeconds) || holdSeconds < 0.0f) return;

    m_LiftHeight = height;
    m_LiftRiseSeconds = riseSeconds;
    m_LiftSeconds = riseSeconds + holdSeconds;
    m_LiftElapsedSeconds = 0.0f;
    m_KnockbackRemaining = 0.0f;
    m_IsKnockbackLaunchPending = false;
    m_Velocity = Vector3::Zero;
    m_SlopeSlideVelocity = Vector3::Zero;
}

void CharacterMovementComponent::StopLift()
{
    if (IsLiftActive())
    {
        m_LiftElapsedSeconds = m_LiftSeconds;
        m_Velocity.y = 0.0f;
    }
}

void CharacterMovementComponent::Update(
    Transform& transform,
    const StageCollisionData& collision,
    const Vector3& horizontalVelocity,
    bool isJumpRequested,
    float deltaTime,
    std::optional<float> airJumpVelocity,
    bool canFallOffLedge,
    bool isRailAlignRequested,
    std::optional<float> verticalVelocity,
    bool canJumpAfterLedge)
{
    m_HasLandedThisFrame = false;
    m_HasJumpedThisFrame = false;
    m_HasDoubleJumpedThisFrame = false;

    if (!std::isfinite(deltaTime) || deltaTime < 0.0f ||
        !std::isfinite(horizontalVelocity.x) || !std::isfinite(horizontalVelocity.z) ||
        (verticalVelocity && !std::isfinite(*verticalVelocity)))
    {
        return;
    }

    Vector3 appliedHorizontalVelocity = horizontalVelocity;
    if (IsLiftActive())
    {
        // 軽い多段被弾ではリセットせず、同じ曲線で一度だけ持ち上げる。
        const float seconds = std::min(deltaTime, kMaximumFrameSeconds);
        // 上昇が終わった後の静止中は、割合が 1 のままなので速度は 0（その高さで浮く）。
        const float previousRatio = std::min(m_LiftElapsedSeconds / m_LiftRiseSeconds, 1.0f);
        m_LiftElapsedSeconds = std::min(m_LiftElapsedSeconds + seconds, m_LiftSeconds);
        const float ratio = std::min(m_LiftElapsedSeconds / m_LiftRiseSeconds, 1.0f);
        const float previousHeight = m_LiftHeight * previousRatio * previousRatio * (3.0f - 2.0f * previousRatio);
        const float height = m_LiftHeight * ratio * ratio * (3.0f - 2.0f * ratio);
        verticalVelocity = (seconds > 0.0f) ? (height - previousHeight) / seconds : 0.0f;
        appliedHorizontalVelocity = Vector3::Zero;
        isJumpRequested = false;
        airJumpVelocity.reset();
        canFallOffLedge = true;
        isRailAlignRequested = false;
    }
    MovementStep step{transform.GetPosition(), transform.GetScale(), m_LocalBounds, collision,
        Vector3(appliedHorizontalVelocity.x, m_Velocity.y, appliedHorizontalVelocity.z), m_IsGrounded};

    // 出生直後・崖から離れた直後にも、現在の位置で接地を確認してからジャンプを判定する。
    step.m_IsGrounded = false;
    step.m_IsOnSteepSlope = m_IsOnSteepSlope;
    // 滞空中は近くの床へ吸着させない。被弾による外力は通常どおり優先する。
    if (IsKnockbackActive())
    {
        verticalVelocity.reset();
    }
    const bool isHovering = verticalVelocity && *verticalVelocity == 0.0f;
    if (isHovering)
    {
        step.m_IsOnSteepSlope = false;
    }
    if (verticalVelocity)
    {
        step.m_Velocity.y = *verticalVelocity;
    }
    if (!isHovering)
    {
        step.UpdateGroundProbe();
    }
    const bool isPreviouslyGrounded = step.m_IsGrounded;
    if (IsKnockbackActive())
    {
        isJumpRequested = false;
        airJumpVelocity.reset();
        canFallOffLedge = true;
    }
    if (m_IsKnockbackLaunchPending && deltaTime > 0.0f)
    {
        step.m_Velocity.y = m_KnockbackVelocity.y;
        step.m_IsGrounded = false;
        m_IsKnockbackLaunchPending = false;
    }
    if (isJumpRequested && (isPreviouslyGrounded || canJumpAfterLedge))
    {
        step.m_Velocity.y = m_Settings.JumpVelocity;
        step.m_IsGrounded = false;
        m_HasJumpedThisFrame = true;
    }
    else if (!isPreviouslyGrounded && airJumpVelocity && std::isfinite(*airJumpVelocity) && *airJumpVelocity > 0.0f)
    {
        // 二段ジャンプは現在の上下速度を初速へ置き換える。回数制限は動作側が判断する。
        step.m_Velocity.y = *airJumpVelocity;
        m_HasJumpedThisFrame = true;
        m_HasDoubleJumpedThisFrame = true;
    }
    if (m_HasJumpedThisFrame)
    {
        m_JumpStartPosition = step.m_Position;
    }
    const std::vector<Vector3>& railPath = m_AreaSettings.RailPathPoints;
    const float railSpeed = Horizontal(appliedHorizontalVelocity).Length();
    bool isForwardAlongRail = false;
    bool hasRailPathMovement = false;
    if (railPath.size() >= 2 && railSpeed > 0.0f)
    {
        const float forward = GetRailPathDirection(step.m_Position, 1.0f).Dot(appliedHorizontalVelocity);
        const float backward = GetRailPathDirection(step.m_Position, -1.0f).Dot(appliedHorizontalVelocity);
        isForwardAlongRail = forward >= backward;
        hasRailPathMovement = std::max(forward, backward) > 0.0f;
    }
    if (deltaTime > 0.0f)
    {
        // 大きなフレーム時間でも壁・天井を抜けないよう、物理だけを小分けにする。
        const int steps = std::max(1, static_cast<int>(std::ceil(std::min(deltaTime, kMaximumFrameSeconds) / kPhysicsStepSeconds)));
        const float stepSeconds = std::min(deltaTime, kMaximumFrameSeconds) / static_cast<float>(steps);
        for (int index = 0; index < steps; ++index)
        {
            const Vector3 startPosition = step.m_Position;
            const bool isLedgeFallPrevented = !canFallOffLedge && step.m_IsGrounded && step.m_Velocity.y <= 0.0f;
            // 動作の要求速度を各ステップで適用し、壁に向かう成分は衝突解算で除く。
            Vector3 requestedVelocity = appliedHorizontalVelocity;
            bool isRailPathResolved = false;
            if (m_KnockbackRemaining > 0.0f)
            {
                const float activeSeconds = std::min(stepSeconds, m_KnockbackRemaining);
                const float nextRemaining = m_KnockbackRemaining - activeSeconds;
                const float averageWeight = (m_KnockbackRemaining + nextRemaining) * 0.5f / m_KnockbackSeconds;
                requestedVelocity = m_KnockbackVelocity * (averageWeight * activeSeconds / stepSeconds);
                m_KnockbackRemaining = nextRemaining;
            }
            else if (!railPath.empty())
            {
                requestedVelocity = Vector3::Zero;
                if (hasRailPathMovement)
                {
                    // 節点までの移動と、その先の移動を別々に衝突解算する。
                    step.ResolveRailPath(railPath, isForwardAlongRail, railSpeed, stepSeconds);
                    isRailPathResolved = true;
                }
            }
            else if (isRailAlignRequested)
            {
                // 回軌補正も速度として同じ衝突解算へ渡す。Transform を直接動かさない。
                requestedVelocity += CalculateAreaRailCorrection(step.m_Position, stepSeconds) / stepSeconds;
            }
            if (!isRailPathResolved)
            {
                step.m_Velocity.x = requestedVelocity.x;
                step.m_Velocity.z = requestedVelocity.z;
                step.ResolveHorizontalMovement(step.m_Velocity, stepSeconds);
            }
            if (verticalVelocity)
            {
                step.m_Velocity.y = (step.m_IsGrounded) ? 0.0f : *verticalVelocity;
            }
            else
            {
                step.m_Velocity.y += m_Settings.Gravity * stepSeconds;
            }
            if (!isHovering)
            {
                step.ResolveVerticalMovement(step.m_Velocity, stepSeconds);
                step.ApplySteepSlide(stepSeconds);
                step.UpdateGroundProbe();
            }
            else
            {
                step.LiftOntoWalkableGround();
            }
            if (isLedgeFallPrevented && step.m_IsGrounded)
            {
                Vector3 lookAheadDirection = step.m_Position - startPosition;
                lookAheadDirection.y = 0.0f;
                if (lookAheadDirection.LengthSquared() > 1.0e-6f)
                {
                    lookAheadDirection.Normalize();
                    // 歩ける最も急な坂を下った分までは崖ではない。それより下にしか床がなければ崖とみなす。
                    const Vector3 lookAheadPosition = step.m_Position + lookAheadDirection * kLedgeLookAheadDistance;
                    const float slopeDrop =
                        kLedgeLookAheadDistance * MovementStep::kWalkableSlopeTangent + MovementStep::kGroundProbeDistance;
                    float groundHeight = 0.0f;
                    step.m_IsGrounded = step.FindWalkableGround(
                        lookAheadPosition, lookAheadPosition.y - slopeDrop, lookAheadPosition.y + slopeDrop, groundHeight);
                }
            }
            if (isLedgeFallPrevented && !step.m_IsGrounded)
            {
                // 崖際の予測地点に地面がなければ、この小ステップを取り消す。
                step.m_Position = startPosition;
                step.m_Velocity = Vector3::Zero;
                step.m_SlopeSlideVelocity = Vector3::Zero;
                step.m_IsGrounded = true;
                step.m_IsOnSteepSlope = false;
            }
        }
    }
    transform.SetPosition(step.m_Position);
    m_Capsule = step.BuildCapsuleAt(step.m_Position);
    m_Velocity = step.m_Velocity;
    m_SlopeSlideVelocity = step.m_SlopeSlideVelocity;
    m_IsOnSteepSlope = step.m_IsOnSteepSlope;
    // 出生時の初回接地は着地動作として扱わない。
    m_HasLandedThisFrame = m_IsPhysicsFrameAvailable && !m_IsGrounded && step.m_IsGrounded;
    m_IsPhysicsFrameAvailable = m_IsPhysicsFrameAvailable || deltaTime > 0.0f;
    m_IsGrounded = step.m_IsGrounded;
}

Vector3 CharacterMovementComponent::GetRailPathDirection(const Vector3& position, float axisInput) const
{
    const std::vector<Vector3>& points = m_AreaSettings.RailPathPoints;
    if (points.size() < 2 || axisInput == 0.0f) return Vector3::Zero;

    const bool isForward = axisInput > 0.0f;
    const RailPathLocation location = FindRailPathLocation(points, position);
    const std::size_t segment = GetRailSegment(points, location, isForward);
    Vector3 direction = Horizontal(points[segment + 1] - points[segment]);
    direction.Normalize();
    return direction * axisInput;
}

Vector3 CharacterMovementComponent::ConstrainAreaDirection(const Vector3& direction) const
{
    Vector3 horizontal{direction.x, 0.0f, direction.z};
    if (!m_AreaSettings.RailPathPoints.empty() ||
        (m_AreaSettings.Mode != AreaMovementMode::SideAxis && m_AreaSettings.Mode != AreaMovementMode::Rail))
    {
        return horizontal;
    }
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
    if (!m_AreaSettings.IsRailAlignmentEnabled || deltaTime <= 0.0f) return Vector3::Zero;

    Vector3 axis = m_AreaSettings.RailAxis;
    axis.y = 0.0f;
    if (axis.LengthSquared() <= 1.0e-6f) return Vector3::Zero;

    axis.Normalize();
    const Vector3 offset = position - m_AreaSettings.RailPoint;
    Vector3 correction = m_AreaSettings.RailPoint + axis * offset.Dot(axis) - position;
    correction.y = 0.0f;
    return correction * (1.0f - std::exp(-m_AreaSettings.RailAlignSpeed * deltaTime));
}
