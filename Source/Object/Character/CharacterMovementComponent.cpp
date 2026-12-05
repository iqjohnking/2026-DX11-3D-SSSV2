#include "Object/Character/CharacterMovementComponent.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <span>

#include "Collision/EnvironmentSurfaceQuery.h"
#include "Collision/StageCollisionData.h"

#include "Object/Transform.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr float kMaximumFrameSeconds = 0.25f;
    constexpr float kPhysicsStepSeconds = 1.0f / 120.0f;
    constexpr float kLedgeLookAheadDistance = 0.15f;

    Vector3 Horizontal(Vector3 value)
    {
        value.y = 0.0f;
        return value;
    }

    // 箱と円柱の上面の高さ。上面を持たない形状は無限大。
    float GetFlatTopY(const Collider& collider)
    {
        if (collider.type == ColliderType::OBB)
        {
            const BoundingBoxOBB& box = collider.obb;
            return box.WorldCenter.y + (std::abs(box.AxisX.y) * box.LengthX + std::abs(box.AxisY.y) * box.LengthY +
                std::abs(box.AxisZ.y) * box.LengthZ) * 0.5f;
        }
        if (collider.type == ColliderType::Cylinder)
        {
            return collider.cylinder.Center.y + collider.cylinder.Height * 0.5f;
        }
        return std::numeric_limits<float>::infinity();
    }

    // 膠囊と地形の接触。Ramp は法線 Y が [minFaceNormalY, maxFaceNormalY] の面だけを見る。箱と円柱は面の法線を返す。
    bool GetTerrainCapsuleContact(const BoundingCapsule& capsule, const Vector3& displacement, const Collider& collider,
        float minFaceNormalY, float maxFaceNormalY, CollisionContact& outContact)
    {
        const bool isSweeping = displacement.LengthSquared() > 1.0e-6f;
        switch (collider.type)
        {
        case ColliderType::OBB:
            return isSweeping ? GetSweptCapsuleOBBEntryContact(capsule, displacement, collider.obb, outContact)
                              : GetCapsuleOBBContact(capsule, collider.obb, outContact);
        case ColliderType::Cylinder:
            return isSweeping ? GetSweptCapsuleCylinderEntryContact(capsule, displacement, collider.cylinder, outContact)
                              : GetCapsuleCylinderContact(capsule, collider.cylinder, outContact);
        case ColliderType::Ramp:
            return isSweeping
                ? GetSweptCapsuleRampEntryContact(capsule, displacement, collider.ramp, outContact, minFaceNormalY, maxFaceNormalY)
                : GetCapsuleRampContact(capsule, collider.ramp, outContact, minFaceNormalY, maxFaceNormalY);
        default:
            return false;
        }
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

    // ----- 軌道の経路 -----

    constexpr float kRailNodeTolerance = 0.0011f;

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
    static constexpr int kMinimumSupportSamples = 3; // 全種類の地面で共通の最小支持点数。段差の高さ以内なら 1 点でよい。
    static constexpr float kWalkableSlopeTangent = 1.19175359f; // tan(50度)
    static constexpr float kSteepSlopeSlideSpeed = 4.0f;
    // これ以下の法線 Y は垂直・下向きの面。上向きの面（床・急斜面）は足元の射線で、それ以外は膠囊の接触で扱う。
    // 射線側（鉛直線と面の交差）が垂直とみなす値と同じにして、どの面もどちらか一方だけで扱う。
    static constexpr float kVerticalFaceNormalY = 1.0e-6f;

    // 解く手順（StepPhysics の順）
    void ResolveHorizontalMovement(Vector3& velocity, float deltaTime);
    void ResolveHorizontalCollision(Vector3& velocity, float deltaTime);
    bool TryStepMovement(const Vector3& startPosition, bool isWallContactPreviouslyPresent);
    // 下向きの斜面（傾いた天井）へ横から入った時の処理。空中なら面の下へ押し下げ、床との間に挟まる時は壁として止める。
    void ResolveSlopedCeiling(const Vector3& startPosition, Vector3& velocity);
    void ResolveRailPath(const std::vector<Vector3>& points, bool isForward, float speed, float deltaTime);
    void ResolveVerticalMovement(Vector3& velocity, float deltaTime);
    void ApplySteepSlide(float deltaTime);
    void UpdateGroundProbe();
    // 高度を保つ間（空中回避など）も、歩ける面に足が埋まったら面の上へ持ち上げて接地にする。下へは追従しない。
    void LiftOntoWalkableGround();
    // 崖際の停止。進んだ先に歩ける床がなければ、この小ステップを startPosition へ戻す。
    void PreventLedgeFall(const Vector3& startPosition);

    // 衝突と足場の問い合わせ
    BoundingCapsule BuildCapsuleAt(const Vector3& position) const;
    bool FindWallContact(
        const BoundingCapsule& capsule,
        const Vector3& horizontalDisplacement,
        CollisionContact& outContact) const;
    // 垂直から天井手前までの面（-cos45° < n.y <= 0）を、全形状で同じ膠囊の接触で壁として返す。
    bool FindCapsuleWallContact(
        const BoundingCapsule& capsule,
        const Vector3& horizontalDisplacement,
        CollisionContact& outContact) const;
    // 歩けない急斜面を足元の射線で壁として返す。立っている面より上に出た分だけ水平に押し戻す。
    bool FindSteepWallContact(
        const BoundingCapsule& capsule,
        const Vector3& horizontalDisplacement,
        CollisionContact& outContact) const;
    bool FindCeilingContact(const BoundingCapsule& capsule, CollisionContact& outContact) const;
    struct GroundSurface
    {
        std::optional<float> WalkableHeight;
        std::optional<float> SteepHeight;
        Vector3 SteepNormal{};
    };
    // 足場の検索は位置を引数で受け、移動中の状態（m_Position など）を読まない。別の地点も状態を変えずに調べられる。
    // 足元 9 点で頭の高さから鉛直線を下ろし、最初に当たった面を法線だけで歩ける面と急斜面に分ける。形状の種類は問わない。
    GroundSurface FindGround(const Vector3& position, float minY, float maxY) const;
    bool FindWalkableGround(const Vector3& position, float minY, float maxY, float& outHeight) const;
};

// ===== 準備 =====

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

// ===== 開始 =====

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

// ===== 毎フレーム =====

void CharacterMovementComponent::Update(Transform& transform, const StageCollisionData& collision, MoveRequest request, float deltaTime)
{
    m_HasLandedThisFrame = false;
    m_HasJumpedThisFrame = false;
    m_HasDoubleJumpedThisFrame = false;

    if (!std::isfinite(deltaTime) || deltaTime < 0.0f ||
        !std::isfinite(request.HorizontalVelocity.x) || !std::isfinite(request.HorizontalVelocity.z) ||
        (request.VerticalVelocity && !std::isfinite(*request.VerticalVelocity)))
    {
        return;
    }

    ApplyLiftOverride(request, deltaTime);
    ApplyKnockbackOverride(request);
    MovementStep step{transform.GetPosition(), transform.GetScale(), m_LocalBounds, collision,
        Vector3(request.HorizontalVelocity.x, m_Velocity.y, request.HorizontalVelocity.z), m_IsGrounded};

    // 出生直後・崖から離れた直後にも、現在の位置で接地を確認してからジャンプを判定する。
    step.m_IsGrounded = false;
    step.m_IsOnSteepSlope = m_IsOnSteepSlope;
    const bool isHovering = request.VerticalVelocity && *request.VerticalVelocity == 0.0f;
    if (isHovering)
    {
        step.m_IsOnSteepSlope = false;
    }
    if (request.VerticalVelocity)
    {
        step.m_Velocity.y = *request.VerticalVelocity;
    }
    if (!isHovering)
    {
        step.UpdateGroundProbe();
    }
    ApplyLaunch(step, request, deltaTime);
    const RailMove railMove = FindRailMove(step.m_Position, request.HorizontalVelocity);
    if (deltaTime > 0.0f)
    {
        // 大きなフレーム時間でも壁・天井を抜けないよう、物理だけを小分けにする。
        const int steps = std::max(1, static_cast<int>(std::ceil(std::min(deltaTime, kMaximumFrameSeconds) / kPhysicsStepSeconds)));
        const float stepSeconds = std::min(deltaTime, kMaximumFrameSeconds) / static_cast<float>(steps);
        for (int index = 0; index < steps; ++index)
        {
            StepPhysics(step, request, railMove, isHovering, stepSeconds);
        }
    }
    CommitStep(transform, step, deltaTime);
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

// ===== 終了 =====

void CharacterMovementComponent::StopLift()
{
    if (IsLiftActive())
    {
        m_LiftElapsedSeconds = m_LiftSeconds;
        m_Velocity.y = 0.0f;
    }
}

// ===== 細部 =====

// ----- Update の手順 -----

// 浮かされている間は、動作側の要求を上昇曲線の上下速度に置き換える。
void CharacterMovementComponent::ApplyLiftOverride(MoveRequest& request, float deltaTime)
{
    if (!IsLiftActive()) return;

    // 軽い多段被弾ではリセットせず、同じ曲線で一度だけ持ち上げる。
    const float seconds = std::min(deltaTime, kMaximumFrameSeconds);
    // 上昇が終わった後の静止中は、割合が 1 のままなので速度は 0（その高さで浮く）。
    const float previousRatio = std::min(m_LiftElapsedSeconds / m_LiftRiseSeconds, 1.0f);
    m_LiftElapsedSeconds = std::min(m_LiftElapsedSeconds + seconds, m_LiftSeconds);
    const float ratio = std::min(m_LiftElapsedSeconds / m_LiftRiseSeconds, 1.0f);
    const float previousHeight = m_LiftHeight * previousRatio * previousRatio * (3.0f - 2.0f * previousRatio);
    const float height = m_LiftHeight * ratio * ratio * (3.0f - 2.0f * ratio);
    request.VerticalVelocity = (seconds > 0.0f) ? (height - previousHeight) / seconds : 0.0f;
    request.HorizontalVelocity = Vector3::Zero;
    request.IsJumpRequested = false;
    request.AirJumpVelocity.reset();
    request.CanFallOffLedge = true;
    request.IsRailAlignRequested = false;
}

// 被弾による外力の間は、ジャンプ・滞空・崖際の停止を受け付けない。
void CharacterMovementComponent::ApplyKnockbackOverride(MoveRequest& request) const
{
    if (!IsKnockbackActive()) return;

    // 滞空中は近くの床へ吸着させない。被弾による外力は通常どおり優先する。
    request.VerticalVelocity.reset();
    request.IsJumpRequested = false;
    request.AirJumpVelocity.reset();
    request.CanFallOffLedge = true;
}

// 外力の打ち上げ・地上ジャンプ・二段ジャンプの初速を与える。step.m_IsGrounded は移動前の接地。
void CharacterMovementComponent::ApplyLaunch(MovementStep& step, const MoveRequest& request, float deltaTime)
{
    const bool isPreviouslyGrounded = step.m_IsGrounded;
    if (m_IsKnockbackLaunchPending && deltaTime > 0.0f)
    {
        step.m_Velocity.y = m_KnockbackVelocity.y;
        step.m_IsGrounded = false;
        m_IsKnockbackLaunchPending = false;
    }
    if (request.IsJumpRequested && (isPreviouslyGrounded || request.CanJumpAfterLedge))
    {
        step.m_Velocity.y = m_Settings.JumpVelocity;
        step.m_IsGrounded = false;
        m_HasJumpedThisFrame = true;
    }
    else if (!isPreviouslyGrounded && request.AirJumpVelocity && std::isfinite(*request.AirJumpVelocity) && *request.AirJumpVelocity > 0.0f)
    {
        // 二段ジャンプは現在の上下速度を初速へ置き換える。回数制限は動作側が判断する。
        step.m_Velocity.y = *request.AirJumpVelocity;
        m_HasJumpedThisFrame = true;
        m_HasDoubleJumpedThisFrame = true;
    }
    if (m_HasJumpedThisFrame)
    {
        m_JumpStartPosition = step.m_Position;
    }
}

// 軌道の経路がある区域で、要求速度がどちら向きに進むか。
CharacterMovementComponent::RailMove CharacterMovementComponent::FindRailMove(const Vector3& position, const Vector3& horizontalVelocity) const
{
    RailMove railMove;
    railMove.Speed = Horizontal(horizontalVelocity).Length();
    if (m_AreaSettings.RailPathPoints.size() >= 2 && railMove.Speed > 0.0f)
    {
        const float forward = GetRailPathDirection(position, 1.0f).Dot(horizontalVelocity);
        const float backward = GetRailPathDirection(position, -1.0f).Dot(horizontalVelocity);
        railMove.IsForward = forward >= backward;
        railMove.HasMovement = std::max(forward, backward) > 0.0f;
    }
    return railMove;
}

// 物理の小ステップ一回分。水平（外力・軌道・要求速度）→ 上下 → 崖際の停止の順に解く。
void CharacterMovementComponent::StepPhysics(MovementStep& step, const MoveRequest& request, const RailMove& railMove, bool isHovering, float stepSeconds)
{
    const std::vector<Vector3>& railPath = m_AreaSettings.RailPathPoints;
    const Vector3 startPosition = step.m_Position;
    const bool isLedgeFallPrevented = !request.CanFallOffLedge && step.m_IsGrounded && step.m_Velocity.y <= 0.0f;
    // 動作の要求速度を各ステップで適用し、壁に向かう成分は衝突解算で除く。
    Vector3 requestedVelocity = request.HorizontalVelocity;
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
        if (railMove.HasMovement)
        {
            // 節点までの移動と、その先の移動を別々に衝突解算する。
            step.ResolveRailPath(railPath, railMove.IsForward, railMove.Speed, stepSeconds);
            isRailPathResolved = true;
        }
    }
    else if (request.IsRailAlignRequested)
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
    if (request.VerticalVelocity)
    {
        step.m_Velocity.y = (step.m_IsGrounded) ? 0.0f : *request.VerticalVelocity;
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
    if (isLedgeFallPrevented)
    {
        step.PreventLedgeFall(startPosition);
    }
}

// 解いた結果を Transform と保持する状態へ書き戻し、着地を判定する。
void CharacterMovementComponent::CommitStep(Transform& transform, const MovementStep& step, float deltaTime)
{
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

// ----- 移動の小ステップ：解く手順（StepPhysics の順） -----

void CharacterMovementComponent::MovementStep::ResolveHorizontalMovement(Vector3& velocity, float deltaTime)
{
    const Vector3 startPosition = m_Position;
    ResolveHorizontalCollision(velocity, deltaTime);
    ResolveSlopedCeiling(startPosition, velocity);
    m_HorizontalTravel += Horizontal(m_Position - startPosition).Length();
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

void CharacterMovementComponent::MovementStep::ResolveVerticalMovement(Vector3& velocity, float deltaTime)
{
    const float previousY = m_Position.y;
    const bool isPreviouslySupported = m_IsGrounded || m_IsOnSteepSlope;
    // 足場にいた時は、この間の水平移動で歩ける最も急な坂を上り下りした分まで追従する。全種類の地面で共通。
    const float followDistance = isPreviouslySupported ? m_HorizontalTravel * kWalkableSlopeTangent : 0.0f;
    m_HorizontalTravel = 0.0f;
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

    // 壁の判定までは前の接地・滑落状態を使う（急斜面の壁を立っている面から判定するため）。
    m_IsGrounded = false;
    m_IsOnSteepSlope = false;
    if (velocity.y <= 0.0f)
    {
        const float minY = m_Position.y - followDistance - 0.02f;
        const float maxY = previousY + followDistance + 0.05f;
        const GroundSurface ground = FindGround(m_Position, minY, maxY);
        // 歩ける面より高い急斜面に乗った時は、接地ではなく滑落として扱う。
        if (ground.SteepHeight && (!ground.WalkableHeight || *ground.SteepHeight > *ground.WalkableHeight))
        {
            m_Position.y = *ground.SteepHeight;
            velocity.y = 0.0f;
            m_IsOnSteepSlope = true;
            m_SteepSlopeNormal = ground.SteepNormal;
        }
        else if (ground.WalkableHeight)
        {
            m_Position.y = *ground.WalkableHeight;
            velocity.y = 0.0f;
            m_IsGrounded = true;
        }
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

// 崖際で止まる小ステップ。進んだ先の少し前に歩ける床がなければ、この小ステップを取り消す。
void CharacterMovementComponent::MovementStep::PreventLedgeFall(const Vector3& startPosition)
{
    if (m_IsGrounded)
    {
        Vector3 lookAheadDirection = m_Position - startPosition;
        lookAheadDirection.y = 0.0f;
        if (lookAheadDirection.LengthSquared() > 1.0e-6f)
        {
            lookAheadDirection.Normalize();
            // 歩ける最も急な坂を下った分までは崖ではない。それより下にしか床がなければ崖とみなす。
            const Vector3 lookAheadPosition = m_Position + lookAheadDirection * kLedgeLookAheadDistance;
            const float slopeDrop = kLedgeLookAheadDistance * kWalkableSlopeTangent + kGroundProbeDistance;
            float groundHeight = 0.0f;
            m_IsGrounded = FindWalkableGround(lookAheadPosition, lookAheadPosition.y - slopeDrop, lookAheadPosition.y + slopeDrop, groundHeight);
        }
    }
    if (!m_IsGrounded)
    {
        // 崖際の予測地点に地面がなければ、この小ステップを取り消す。
        m_Position = startPosition;
        m_Velocity = Vector3::Zero;
        m_SlopeSlideVelocity = Vector3::Zero;
        m_IsGrounded = true;
        m_IsOnSteepSlope = false;
    }
}

// ----- 移動の小ステップ：衝突と足場の問い合わせ -----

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
    if (FindCapsuleWallContact(capsule, horizontalDisplacement, contact)) deepest.Consider(contact);
    if (FindSteepWallContact(capsule, horizontalDisplacement, contact)) deepest.Consider(contact);
    outContact = deepest.Contact;
    return deepest.IsFound;
}

bool CharacterMovementComponent::MovementStep::FindCapsuleWallContact(
    const BoundingCapsule& capsule,
    const Vector3& horizontalDisplacement,
    CollisionContact& outContact) const
{
    // 接触の向きで分ける。上向きの接触（上面や縁の上に乗っている）は足元の射線が床・急斜面として扱う。
    const float footY = std::min(capsule.StartPoint.y, capsule.EndPoint.y) - capsule.Radius;
    DeepestContact deepest;
    for (const Collider& collider : m_Collision.Terrain)
    {
        // 箱と円柱は面の法線しか返さないため、上面と同じ高さで横から入ると側面を壁として返す。
        // 足元が上面以上なら横の面には届かないので除く（同じ高さで並んだ箱の継ぎ目で止まらない）。
        if (footY >= GetFlatTopY(collider) - kCollisionSkinWidth) continue;

        CollisionContact contact{};
        if (GetTerrainCapsuleContact(capsule, horizontalDisplacement, collider,
                -kCeilingNormalThreshold, kVerticalFaceNormalY, contact) &&
            contact.Normal.y <= kVerticalFaceNormalY && contact.Normal.y > -kCeilingNormalThreshold)
        {
            deepest.Consider(contact);
        }
    }
    outContact = deepest.Contact;
    return deepest.IsFound;
}

bool CharacterMovementComponent::MovementStep::FindSteepWallContact(
    const BoundingCapsule& capsule,
    const Vector3& horizontalDisplacement,
    CollisionContact& outContact) const
{
    const float footY = std::min(capsule.StartPoint.y, capsule.EndPoint.y) - capsule.Radius;
    const float topY = std::max(capsule.StartPoint.y, capsule.EndPoint.y) + capsule.Radius;
    const Vector3 start(capsule.StartPoint.x, footY, capsule.StartPoint.z);
    const Vector3 destination(start.x + horizontalDisplacement.x, footY, start.z + horizontalDisplacement.z);
    const float lowestY = -std::numeric_limits<float>::max();

    // 足場がある時は足を立っている面の上の円盤（足元 9 点）、ない時は足元の一点として扱う。
    // 空中で円盤にすると、坂の上側の点に押され続けて着地できないため。
    const bool isSupported = m_IsGrounded || m_IsOnSteepSlope;
    Vector3 supportNormal = Vector3::Up;
    float supportStartY = footY;
    if (isSupported)
    {
        const EnvironmentSurfaceQuery::SampleHits startHits =
            EnvironmentSurfaceQuery::CastDownSamples(m_Collision, {&start, 1}, topY, lowestY);
        if (startHits[0] && std::abs(startHits[0]->Hit.Height - footY) <= kGroundProbeDistance &&
            startHits[0]->Hit.Normal.y > kVerticalFaceNormalY)
        {
            supportNormal = startHits[0]->Hit.Normal;
            // 足が面より少し沈んでいても（滑落中の誤差）、面そのものを基準にして全点が押し返さないようにする。
            supportStartY = std::max(footY, startHits[0]->Hit.Height);
        }
    }
    const EnvironmentSurfaceQuery::SamplePoints points = EnvironmentSurfaceQuery::BuildSamplePoints(
        destination, Vector3(1.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, 1.0f), capsule.Radius);
    const std::span<const Vector3> feet(points.data(), isSupported ? points.size() : 1);
    const EnvironmentSurfaceQuery::SampleHits hits = EnvironmentSurfaceQuery::CastDownSamples(m_Collision, feet, topY, lowestY);

    DeepestContact deepest;
    for (std::size_t index = 0; index < feet.size(); ++index)
    {
        if (!hits[index]) continue;

        const EnvironmentSurfaceQuery::SurfaceHit& hit = hits[index]->Hit;
        const float horizontalLength = std::sqrt(hit.Normal.x * hit.Normal.x + hit.Normal.z * hit.Normal.z);
        if (hit.Normal.y >= kWalkableNormalY || hit.Normal.y <= kVerticalFaceNormalY || horizontalLength <= 1.0e-6f) continue;

        // 周りの点は立っている面をこの点まで延ばした高さと比べる（滑っている面そのものでは押されない）。
        // 中心（足元）は今の足の高さと比べ、急斜面を登る向きの移動だけを押し戻す。横と下りは止めない。
        const float supportY = index == 0 ? supportStartY : supportStartY -
            (supportNormal.x * (feet[index].x - start.x) + supportNormal.z * (feet[index].z - start.z)) / supportNormal.y;
        if (hit.Height <= supportY + kCollisionSkinWidth) continue;

        // 面の傾きに沿って、この点の面の高さが立っている面まで下がる水平距離。ただし今回動いた距離まで。
        // 足よりずっと高い所で当たった急斜面（屋根の面に体が入った時など）を傾きで換算すると何メートルも飛ばすため。
        // 動いていない判定（上下の解算・段差の確認）では押さずに当たりだけ返す。
        deepest.Consider({Vector3(hit.Normal.x, 0.0f, hit.Normal.z) / horizontalLength,
            std::min((hit.Height - supportY) * hit.Normal.y / horizontalLength, horizontalDisplacement.Length())});
    }
    outContact = deepest.Contact;
    return deepest.IsFound;
}

// 天井との接触を判定する。天井の接触は、キャラクターが上方向に移動している場合のみ判定する。
bool CharacterMovementComponent::MovementStep::FindCeilingContact(const BoundingCapsule& capsule, CollisionContact& outContact) const
{
    DeepestContact deepest;
    for (const Collider& collider : m_Collision.Terrain)
    {
        CollisionContact contact{};
        if (GetTerrainCapsuleContact(capsule, Vector3::Zero, collider, -1.0f, -kCeilingNormalThreshold, contact) &&
            contact.Normal.y <= -kCeilingNormalThreshold)
        {
            deepest.Consider(contact);
        }
    }

    outContact = deepest.Contact;
    return deepest.IsFound;
}

CharacterMovementComponent::MovementStep::GroundSurface CharacterMovementComponent::MovementStep::FindGround(
    const Vector3& position, float minY, float maxY) const
{
    const BoundingCapsule capsule = BuildCapsuleAt(position);
    // 頭の高さから下ろすので、屋根の下に隠れた面には当たらない。
    const float topY = std::max(capsule.StartPoint.y, capsule.EndPoint.y) + capsule.Radius;
    const EnvironmentSurfaceQuery::SamplePoints points = EnvironmentSurfaceQuery::BuildSamplePoints(
        position, Vector3(1.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, 1.0f), capsule.Radius);
    // 厚みのない Quad は足元の範囲より上なら体が突き抜けているので、その下の床を隠さない。
    const EnvironmentSurfaceQuery::SampleHits hits =
        EnvironmentSurfaceQuery::CastDownSamples(m_Collision, points, topY, minY, maxY);

    // 形状と面の種類（歩ける・急）ごとにまとめ、支持と高さを形状ごとに決める。
    struct Candidate
    {
        const Collider* Source = nullptr;
        bool IsWalkable = false;
        int Count = 0;
        bool IsWithinStep = false;
        std::optional<float> Height;
        Vector3 Normal{};
    };
    std::array<Candidate, EnvironmentSurfaceQuery::kSampleCount> candidates{};
    std::size_t candidateCount = 0;
    for (const std::optional<EnvironmentSurfaceQuery::SampleHit>& sample : hits)
    {
        if (!sample || sample->Hit.Height > maxY || sample->Hit.Normal.y <= kVerticalFaceNormalY) continue;

        const EnvironmentSurfaceQuery::SurfaceHit& hit = sample->Hit;
        const bool isWalkable = hit.Normal.y >= kWalkableNormalY;
        const auto end = candidates.begin() + candidateCount;
        auto candidate = std::find_if(candidates.begin(), end, [&](const Candidate& other)
        {
            return other.Source == sample->Source && other.IsWalkable == isWalkable;
        });
        if (candidate == end)
        {
            // 高さは形状ごとに中心に最も近い点（先に並ぶ点）の面で決める。面を中心の X/Z まで延ばし、坂の上では中心の高さ、
            // 箱の縁では上面の高さにする。ただしその点で触れた高さより上にはしない（稜線の向こうの面や坂の横の縁で浮かない）。
            const float extended = hit.Height -
                (hit.Normal.x * (position.x - hit.Position.x) + hit.Normal.z * (position.z - hit.Position.z)) / hit.Normal.y;
            const float height = std::min(extended, hit.Height);
            *candidate = {sample->Source, isWalkable};
            if (height >= minY)
            {
                candidate->Height = height;
                candidate->Normal = hit.Normal;
            }
            ++candidateCount;
        }
        ++candidate->Count;
        candidate->IsWithinStep |= std::abs(hit.Height - position.y) <= kMaxStepHeight + kCollisionSkinWidth;
    }

    GroundSurface ground;
    const auto consider = [&](bool isWalkable, float height, const Vector3& normal)
    {
        std::optional<float>& target = isWalkable ? ground.WalkableHeight : ground.SteepHeight;
        if (target && height <= *target) return;

        target = height;
        if (!isWalkable) ground.SteepNormal = normal;
    };
    for (std::size_t index = 0; index < candidateCount; ++index)
    {
        // 9 点中 3 点以上、または 1 点でも段差の高さ以内に当たれば支持。形状ごとに数える。全種類の地面で共通。
        const Candidate& candidate = candidates[index];
        if (candidate.Height && (candidate.Count >= kMinimumSupportSamples || candidate.IsWithinStep))
        {
            consider(candidate.IsWalkable, *candidate.Height, candidate.Normal);
        }
    }
    // 高度場の下に立てる場所はないので、足が面より下に入っていたら範囲に関係なく面へ戻す（埋まった出現位置など）。
    for (const Collider& collider : m_Collision.Terrain)
    {
        float height = 0.0f;
        Vector3 normal = Vector3::Up;
        if (collider.type == ColliderType::Heightfield &&
            FindHeightfieldSurface(collider.heightfield, position, height, normal) && height > position.y)
        {
            consider(normal.y >= kWalkableNormalY, height, normal);
        }
    }
    return ground;
}

bool CharacterMovementComponent::MovementStep::FindWalkableGround(const Vector3& position, float minY, float maxY, float& outHeight) const
{
    const GroundSurface ground = FindGround(position, minY, maxY);
    if (!ground.WalkableHeight) return false;

    outHeight = *ground.WalkableHeight;
    return true;
}

// ----- 軌道と区域の制限 -----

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
