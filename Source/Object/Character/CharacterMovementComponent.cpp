#include "Object/Character/CharacterMovementComponent.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <span>
#include <string>

#include "Collision/EnvironmentSurfaceQuery.h"
#include "Collision/StageCollisionData.h"

#include "Object/Transform.h"
#include "Object/ObjectBase.h"

using namespace DirectX::SimpleMath;

#if defined(_DEBUG)
#include <fstream>
#include <imgui.h>
// shortcut: 稜線で止まる原因を調べる一時的な表示。原因が分かったら削除する。
namespace MovementDebug
{
    const CharacterMovementComponent* s_Target = nullptr;
    // 窓を開いている間だけ記録する。
    bool s_IsWindowOpen = false;
    bool s_IsRecording = false;
    // 0: なし、1: 膠囊の接触、2: 急斜面の射線
    int s_LastWallSource = 0;
    struct Record
    {
        bool StartGrounded = false;
        bool StartSteep = false;
        bool EndGrounded = false;
        bool EndSteep = false;
        Vector3 Requested{};
        Vector3 Moved{};
        int HorizontalCapsuleWalls = 0;
        int HorizontalSteepWalls = 0;
        Vector3 HorizontalWallNormal{};
        float HorizontalWallDepth = 0.0f;
        int StepUps = 0;
        int CeilingReverts = 0;
        Vector3 CeilingNormal{};
        int LedgeReverts = 0;
        int VerticalWallPushes = 0;
        int VerticalWallSource = 0;
        Vector3 VerticalWallNormal{};
        float VerticalWallDepth = 0.0f;
        bool HasCenter = false;
        float CenterNormalY = 0.0f;
        float CenterHeight = 0.0f;
        float FootY = 0.0f;
        float EndVelocityY = 0.0f;
        std::optional<float> Walkable;
        std::optional<float> Steep;
    };
    Record s_Current;
    Record s_Shown;
    // 一瞬で終わる出来事は、次に起きるまで残す。
    struct Latched
    {
        int CeilingHits = 0;
        Vector3 CeilingNormal{};
        float CeilingVelocityY = 0.0f;
        float CeilingFootY = 0.0f;
        int SteepEntries = 0;
        float SteepEntryVelocityY = 0.0f;
        float SteepEntryFootY = 0.0f;
        float SteepEntryNormalY = 0.0f;
        float LastApexY = 0.0f;
        float RiseStartY = 0.0f;
    };
    Latched s_Latched;
    bool s_WasRising = false;
    // 空中と状態の変わり目を毎フレーム書き出す。起動してから最初に書く時に作り直す。
    std::ofstream s_Log;
    int s_Frame = 0;
}
#define MOVEMENT_DEBUG(statement) do { if (MovementDebug::s_IsRecording) { statement; } } while (false)
#else
#define MOVEMENT_DEBUG(statement) do {} while (false)
#endif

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
        if (collider.shape == ColliderShape::OBB)
        {
            const BoundingBoxOBB& box = collider.obb;
            return box.WorldCenter.y + (std::abs(box.AxisX.y) * box.LengthX + std::abs(box.AxisY.y) * box.LengthY +
                std::abs(box.AxisZ.y) * box.LengthZ) * 0.5f;
        }
        if (collider.shape == ColliderShape::Cylinder)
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
        switch (collider.shape)
        {
        case ColliderShape::OBB:
            return isSweeping ? GetSweptCapsuleOBBEntryContact(capsule, displacement, collider.obb, outContact)
                              : GetCapsuleOBBContact(capsule, collider.obb, outContact);
        case ColliderShape::Cylinder:
            return isSweeping ? GetSweptCapsuleCylinderEntryContact(capsule, displacement, collider.cylinder, outContact)
                              : GetCapsuleCylinderContact(capsule, collider.cylinder, outContact);
        case ColliderShape::Ramp:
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
    EnvironmentSurfaceQuery::NearbyTerrain& m_NearbyTerrain;
    Vector3 m_Velocity;
    bool m_IsGrounded;
    Vector3 m_SlopeSlideVelocity{};
    bool m_IsOnSteepSlope = false;
    Vector3 m_SteepSlopeNormal{};
    float m_SteepSlideSpeed = 0.0f;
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
    // sin(15度)。傾いた箱の側面とみなす、上向きの面の法線 Y の上限。ステージの傾いた建物はほぼこの角度に収まる。
    static constexpr float kSideFaceNormalY = 0.25881905f;

    // 解く手順（StepPhysics の順）
    void ResolveHorizontalMovement(Vector3& velocity, float deltaTime);
    void ResolveHorizontalCollision(Vector3& velocity, float deltaTime);
    bool TryStepMovement(const Vector3& startPosition, bool isWallContactPreviouslyPresent);
    // 下向きの斜面（傾いた天井）へ横から入った時の処理。空中なら面の下へ押し下げ、床との間に挟まる時は壁として止める。
    void ResolveSlopedCeiling(const Vector3& startPosition, Vector3& velocity);
    void ResolveRailPath(const std::vector<Vector3>& points, bool isForward, float speed, float deltaTime);
    void ResolveVerticalMovement(Vector3& velocity, float deltaTime);
    // maxDescentSpeed を指定すると、滑り落ちる速さの下向き成分をその値までに抑える。gravity は負の重力加速度。
    void ApplySteepSlide(float deltaTime, float gravity, std::optional<float> maxDescentSpeed);
    void UpdateGroundProbe();
    // 高度を保つ間（空中回避など）も、歩ける面に足が埋まったら面の上へ持ち上げて接地にする。下へは追従しない。
    void LiftOntoWalkableGround();
    // 崖際の停止。進んだ先に歩ける床がなければ、この小ステップを startPosition へ戻す。
    void PreventLedgeFall(const Vector3& startPosition);

    // 衝突と足場の問い合わせ
    BoundingCapsule BuildCapsuleAt(const Vector3& position) const;
    // 膠囊と、その水平移動の先までに届く地形。問い合わせは全地形ではなく必ずこれを使う。
    const StageCollisionData& GetTerrainAround(const BoundingCapsule& capsule, const Vector3& displacement = Vector3::Zero) const;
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

        bool IsSteepSupport() const
        {
            return SteepHeight && (!WalkableHeight || *SteepHeight > *WalkableHeight);
        }

        void Consider(float height, const Vector3& normal)
        {
            const bool isWalkable = normal.y >= kWalkableNormalY;
            std::optional<float>& target = isWalkable ? WalkableHeight : SteepHeight;
            if (target && height <= *target) return;

            target = height;
            if (!isWalkable)
            {
                SteepNormal = normal;
            }
        }
    };
    // 足場の検索は位置を引数で受け、移動中の状態（m_Position など）を読まない。別の地点も状態を変えずに調べられる。
    // 足元の範囲にある面を形状ごとに調べ、法線から歩ける面と急斜面に分ける。
    GroundSurface FindGround(const Vector3& position, float minY, float maxY,
        std::optional<float> previousAirFootY = std::nullopt) const;
    bool FindWalkableGround(const Vector3& position, float minY, float maxY, float& outHeight) const;
};

// ===== 準備 =====

bool CharacterMovementComponent::SetSettings(const Settings& settings)
{
    if (!std::isfinite(settings.Gravity) || settings.Gravity > 0.0f ||
        !std::isfinite(settings.JumpVelocity) || settings.JumpVelocity < 0.0f)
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
    StopPull();
    // 多段ヒットは加算せず、最後に受けた外力へ置き換える。
    m_KnockbackVelocity = velocity;
    m_KnockbackSeconds = seconds;
    m_KnockbackRemaining = seconds;
    m_IsKnockbackLaunchPending = velocity.y != 0.0f;
}

void CharacterMovementComponent::StartLift(float height, float riseSeconds, float holdSeconds)
{
    if (!std::isfinite(height) || height <= 0.0f || !std::isfinite(riseSeconds) || riseSeconds <= 0.0f ||
        !std::isfinite(holdSeconds) || holdSeconds < 0.0f) return;

    StopPull();
    m_LiftHeight = height;
    m_LiftRiseSeconds = riseSeconds;
    m_LiftSeconds = riseSeconds + holdSeconds;
    m_LiftElapsedSeconds = 0.0f;
    m_IsLiftPopUp = false;
    m_KnockbackRemaining = 0.0f;
    m_IsKnockbackLaunchPending = false;
    m_Velocity = Vector3::Zero;
    m_SlopeSlideVelocity = Vector3::Zero;
}

void CharacterMovementComponent::StartPopUp(float height, float seconds)
{
    StartLift(height, seconds);
    m_IsLiftPopUp = true;
}

void CharacterMovementComponent::StartPull(const Vector3& displacement, float seconds)
{
    if (!std::isfinite(seconds) || seconds <= 0.0f || !std::isfinite(displacement.LengthSquared())) return;

    m_KnockbackRemaining = 0.0f;
    m_IsKnockbackLaunchPending = false;
    StopLift();
    m_PullVelocity = displacement / seconds;
    m_PullRemainingSeconds = seconds;
    m_SlopeSlideVelocity = Vector3::Zero;
}

// ===== 毎フレーム =====

void CharacterMovementComponent::Update(ObjectBase& object, const StageCollisionData& collision, MoveRequest request, float deltaTime)
{
    m_HasJumpedThisFrame = false;
    m_HasDoubleJumpedThisFrame = false;

    if (!std::isfinite(deltaTime) || deltaTime < 0.0f ||
        !std::isfinite(request.HorizontalVelocity.x) || !std::isfinite(request.HorizontalVelocity.z) ||
        (request.VerticalVelocity && !std::isfinite(*request.VerticalVelocity)))
    {
        return;
    }

#if defined(_DEBUG)
    MovementDebug::s_IsRecording = MovementDebug::s_IsWindowOpen && this == MovementDebug::s_Target && deltaTime > 0.0f;
    const Vector3 debugStartPosition = object.GetWorldPosition();
    MOVEMENT_DEBUG(MovementDebug::s_Current = {});
    MOVEMENT_DEBUG(MovementDebug::s_Current.StartGrounded = m_IsGrounded);
    MOVEMENT_DEBUG(MovementDebug::s_Current.StartSteep = m_IsOnSteepSlope);
    MOVEMENT_DEBUG(MovementDebug::s_Current.Requested = request.HorizontalVelocity);
#endif
    ApplyLiftOverride(request, deltaTime);
    ApplyKnockbackOverride(request);
    const bool isPulling = IsPullActive();
    if (isPulling)
    {
        const float frameSeconds = std::min(deltaTime, kMaximumFrameSeconds);
        const float activeSeconds = std::min(m_PullRemainingSeconds, frameSeconds);
        const float fraction = (frameSeconds > 0.0f) ? activeSeconds / frameSeconds : 0.0f;
        const Vector3 velocity = m_PullVelocity * fraction;
        request = {};
        request.HorizontalVelocity = velocity;
        if (velocity.y != 0.0f || !m_IsGrounded)
        {
            request.VerticalVelocity = velocity.y;
        }
        m_PullRemainingSeconds -= activeSeconds;
    }
    MovementStep step{object.GetWorldPosition(), object.GetWorldScale(), m_LocalBounds, collision, m_NearbyTerrain,
        Vector3(request.HorizontalVelocity.x, m_Velocity.y, request.HorizontalVelocity.z), m_IsGrounded};

    // 出生直後・崖から離れた直後にも、現在の位置で接地を確認してからジャンプを判定する。
    step.m_IsGrounded = false;
    step.m_IsOnSteepSlope = m_IsOnSteepSlope;
    step.m_SteepSlideSpeed = m_SteepSlideSpeed;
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
    if (step.m_Velocity.y > 0.0f)
    {
        // 踏み切った直後から、足元の判定を空中用に切り替える。
        step.m_IsGrounded = false;
        step.m_IsOnSteepSlope = false;
        step.m_SteepSlideSpeed = 0.0f;
    }
    const RailMove railMove = FindRailMove(step.m_Position, request.HorizontalVelocity);
    if (deltaTime > 0.0f)
    {
        // 大きなフレーム時間でも壁・天井を抜けないよう、物理だけを小分けにする。
        const int steps = std::max(1, static_cast<int>(std::ceil(std::min(deltaTime, kMaximumFrameSeconds) / kPhysicsStepSeconds)));
        const float stepSeconds = std::min(deltaTime, kMaximumFrameSeconds) / static_cast<float>(steps);
        for (int index = 0; index < steps; ++index)
        {
            StepPhysics(step, request, railMove, isPulling, isHovering, stepSeconds);
        }
    }
    if (isPulling && !IsPullActive())
    {
        // 引き寄せが終わったら、上下の指定速度を残さない。
        step.m_Velocity.y = 0.0f;
    }
    UpdateSmallDrop(step, request, object.GetWorldPosition().y);
    CommitStep(object, step, deltaTime);
#if defined(_DEBUG)
    if (MovementDebug::s_IsRecording)
    {
        MovementDebug::Record& record = MovementDebug::s_Current;
        record.EndGrounded = m_IsGrounded;
        record.EndSteep = m_IsOnSteepSlope;
        record.Moved = (step.m_Position - debugStartPosition) / deltaTime;
        record.FootY = step.m_Position.y;
        record.EndVelocityY = m_Velocity.y + m_SlopeSlideVelocity.y;
        // 上昇の始まりの高さと頂点の高さ。二段ジャンプは新しい上昇として測り直す。
        MovementDebug::Latched& latched = MovementDebug::s_Latched;
        const bool isRising = m_Velocity.y > 0.0f;
        if (isRising && (!MovementDebug::s_WasRising || m_HasJumpedThisFrame))
        {
            latched.RiseStartY = debugStartPosition.y;
            latched.LastApexY = step.m_Position.y;
        }
        if (MovementDebug::s_WasRising || isRising)
        {
            latched.LastApexY = std::max(latched.LastApexY, step.m_Position.y);
        }
        MovementDebug::s_WasRising = isRising;
        const BoundingCapsule capsule = step.BuildCapsuleAt(step.m_Position);
        const float topY = std::max(capsule.StartPoint.y, capsule.EndPoint.y) + capsule.Radius;
        const EnvironmentSurfaceQuery::SampleHits center = EnvironmentSurfaceQuery::CastDownSamples(
            collision, {&step.m_Position, 1}, topY, step.m_Position.y - 1.0f);
        record.HasCenter = center[0].has_value();
        if (center[0])
        {
            record.CenterNormalY = center[0]->Hit.Normal.y;
            record.CenterHeight = center[0]->Hit.Height;
        }
        MovementDebug::s_IsRecording = false;
        const MovementStep::GroundSurface ground = step.FindGround(step.m_Position,
            step.m_Position.y - MovementStep::kGroundProbeDistance, step.m_Position.y + MovementStep::kGroundProbeDistance);
        record.Walkable = ground.WalkableHeight;
        record.Steep = ground.SteepHeight;
        const MovementDebug::Record previous = MovementDebug::s_Shown;
        MovementDebug::s_Shown = record;

        ++MovementDebug::s_Frame;
        const auto state = [](bool grounded, bool steep) { return grounded ? "G" : steep ? "S" : "A"; };
        const bool isStateChanged = previous.EndGrounded != record.EndGrounded || previous.EndSteep != record.EndSteep;
        if (!record.EndGrounded || isStateChanged || m_HasJumpedThisFrame)
        {
            if (!MovementDebug::s_Log.is_open())
            {
                MovementDebug::s_Log.open("movement_debug.log", std::ios::trunc);
            }
            MovementDebug::s_Log << MovementDebug::s_Frame << " " << state(record.StartGrounded, record.StartSteep) << "->"
                << state(record.EndGrounded, record.EndSteep)
                << " pos " << step.m_Position.x << " " << step.m_Position.y << " " << step.m_Position.z
                << " req " << record.Requested.x << " " << record.Requested.z
                << " moved " << record.Moved.x << " " << record.Moved.y << " " << record.Moved.z
                << " vy " << record.EndVelocityY
                << (m_HasDoubleJumpedThisFrame ? " DOUBLEJUMP" : m_HasJumpedThisFrame ? " JUMP" : "")
                << " center " << (record.HasCenter ? record.CenterHeight : 0.0f) << "/" << record.CenterNormalY
                << " hwall " << record.HorizontalCapsuleWalls << "/" << record.HorizontalSteepWalls
                << " n " << record.HorizontalWallNormal.x << " " << record.HorizontalWallNormal.y << " " << record.HorizontalWallNormal.z
                << " vwall " << record.VerticalWallPushes << " src " << record.VerticalWallSource
                << " n " << record.VerticalWallNormal.x << " " << record.VerticalWallNormal.y << " " << record.VerticalWallNormal.z
                << " ceilTotal " << latched.CeilingHits << " steepEntryTotal " << latched.SteepEntries
                << " apex " << latched.LastApexY << " riseStart " << latched.RiseStartY << "\n";
            MovementDebug::s_Log.flush();
        }
    }
#endif
}

#if defined(_DEBUG)
void CharacterMovementComponent::MarkAsDebugTarget() const
{
    MovementDebug::s_Target = this;
}

void CharacterMovementComponent::DrawDebugWindow(bool& isOpen)
{
    MovementDebug::s_IsWindowOpen = isOpen;
    if (!isOpen) return;

    const MovementDebug::Record& r = MovementDebug::s_Shown;
    const auto flags = [](bool grounded, bool steep) { return grounded ? "Grounded" : steep ? "Steep" : "Air"; };
    if (ImGui::Begin("Movement Debug (temporary)", &isOpen, ImGuiWindowFlags_HorizontalScrollbar))
    {
        ImGui::Text("State: %s -> %s", flags(r.StartGrounded, r.StartSteep), flags(r.EndGrounded, r.EndSteep));
        ImGui::Text("Requested XZ: %.2f, %.2f", r.Requested.x, r.Requested.z);
        ImGui::Text("Moved XYZ: %.2f, %.2f, %.2f", r.Moved.x, r.Moved.y, r.Moved.z);
        ImGui::Separator();
        ImGui::Text("Foot Y: %.3f", r.FootY);
        if (r.HasCenter)
        {
            ImGui::Text("Center surface: Y %.3f, normal Y %.3f (%s)", r.CenterHeight, r.CenterNormalY,
                r.CenterNormalY >= 0.6427876f ? "walkable" : "steep");
        }
        else
        {
            ImGui::Text("Center surface: none");
        }
        ImGui::Text("FindGround walkable: %s", r.Walkable ? std::to_string(*r.Walkable).c_str() : "-");
        ImGui::Text("FindGround steep: %s", r.Steep ? std::to_string(*r.Steep).c_str() : "-");
        ImGui::Separator();
        ImGui::Text("Horizontal wall (capsule / steep ray): %d / %d", r.HorizontalCapsuleWalls, r.HorizontalSteepWalls);
        ImGui::Text("  last normal %.2f, %.2f, %.2f  depth %.3f", r.HorizontalWallNormal.x, r.HorizontalWallNormal.y,
            r.HorizontalWallNormal.z, r.HorizontalWallDepth);
        ImGui::Text("Vertical wall push: %d (source %s)", r.VerticalWallPushes,
            r.VerticalWallSource == 1 ? "capsule" : r.VerticalWallSource == 2 ? "steep ray" : "-");
        ImGui::Text("  last normal %.2f, %.2f, %.2f  depth %.3f", r.VerticalWallNormal.x, r.VerticalWallNormal.y,
            r.VerticalWallNormal.z, r.VerticalWallDepth);
        ImGui::Text("Step ups: %d", r.StepUps);
        ImGui::Text("Sloped ceiling reverts: %d (normal %.2f, %.2f, %.2f)", r.CeilingReverts,
            r.CeilingNormal.x, r.CeilingNormal.y, r.CeilingNormal.z);
        ImGui::Text("Ledge reverts: %d", r.LedgeReverts);
        ImGui::Separator();
        const MovementDebug::Latched& l = MovementDebug::s_Latched;
        ImGui::Text("Velocity Y: %.2f", r.EndVelocityY);
        ImGui::Text("Last rise: start Y %.3f, apex Y %.3f (height %.3f)", l.RiseStartY, l.LastApexY, l.LastApexY - l.RiseStartY);
        ImGui::Text("Ceiling hits while rising: %d", l.CeilingHits);
        ImGui::Text("  last normal %.2f, %.2f, %.2f  velocity Y %.2f  foot Y %.3f", l.CeilingNormal.x, l.CeilingNormal.y,
            l.CeilingNormal.z, l.CeilingVelocityY, l.CeilingFootY);
        ImGui::Text("Steep slope entries from air: %d", l.SteepEntries);
        ImGui::Text("  last velocity Y %.2f  foot Y %.3f  normal Y %.3f", l.SteepEntryVelocityY, l.SteepEntryFootY,
            l.SteepEntryNormalY);
    }
    ImGui::End();
}
#endif

Vector3 CharacterMovementComponent::ConstrainBodyPush(const Transform& transform, const StageCollisionData& collision, const Vector3& displacement) const
{
    MovementStep step{transform.GetPosition(), transform.GetScale(), m_LocalBounds, collision, m_NearbyTerrain,
        Vector3(0.0f, m_Velocity.y, 0.0f), m_IsGrounded};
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

void CharacterMovementComponent::SyncBodyPosition(ObjectBase& object, const StageCollisionData& collision)
{
    MovementStep step{object.GetWorldPosition(), object.GetWorldScale(), m_LocalBounds, collision, m_NearbyTerrain, m_Velocity, m_IsGrounded};
    if (m_IsGrounded)
    {
        step.ResolveVerticalMovement(step.m_Velocity, 0.0f);
        step.UpdateGroundProbe();
        m_IsGrounded = step.m_IsGrounded;
        m_IsOnSteepSlope = step.m_IsOnSteepSlope;
        m_SteepSlideSpeed = step.m_SteepSlideSpeed;
    }
    object.SetWorldPosition(step.m_Position);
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

// 浮かされ始めた高さからの差。
float CharacterMovementComponent::GetLiftOffset(float elapsedSeconds) const
{
    // 上昇が終わった後の静止中は、割合が 1 のままなので速度は 0（その高さで浮く）。
    const float ratio = std::min(elapsedSeconds / m_LiftRiseSeconds, 1.0f);
    if (m_IsLiftPopUp) return m_LiftHeight * 4.0f * ratio * (1.0f - ratio);

    return m_LiftHeight * ratio * ratio * (3.0f - 2.0f * ratio);
}

// 浮かされている間は、動作側の要求を上昇曲線の上下速度に置き換える。
void CharacterMovementComponent::ApplyLiftOverride(MoveRequest& request, float deltaTime)
{
    if (!IsLiftActive()) return;

    // 軽い多段被弾ではリセットせず、同じ曲線で一度だけ持ち上げる。
    const float seconds = std::min(deltaTime, kMaximumFrameSeconds);
    const float previousHeight = GetLiftOffset(m_LiftElapsedSeconds);
    m_LiftElapsedSeconds = std::min(m_LiftElapsedSeconds + seconds, m_LiftSeconds);
    const float height = GetLiftOffset(m_LiftElapsedSeconds);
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
void CharacterMovementComponent::StepPhysics(MovementStep& step, const MoveRequest& request, const RailMove& railMove, bool isPulling, bool isHovering, float stepSeconds)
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
    else if (!isPulling && !railPath.empty())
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
        // 下向きの速度指定（子機での緩降など）は、急斜面を滑る時の落ちる速さにも上限として効かせる。
        std::optional<float> maxDescentSpeed;
        if (request.VerticalVelocity && *request.VerticalVelocity < 0.0f)
        {
            maxDescentSpeed = -*request.VerticalVelocity;
        }
        step.ApplySteepSlide(stepSeconds, m_Settings.Gravity, maxDescentSpeed);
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

// 歩いて足場を離れてから落ちた高さを追う。m_IsGrounded はまだ前の更新の値。startFootY はこの更新で動く前の足の高さ。
void CharacterMovementComponent::UpdateSmallDrop(const MovementStep& step, const MoveRequest& request, float startFootY)
{
    // 跳躍・打ち上げ・外力・上下速度の指定（滞空や緩降など）による空中は、小さな段差として扱わない。
    const bool isLaunched = m_HasJumpedThisFrame || step.m_Velocity.y > 0.0f || IsKnockbackActive();
    if (isLaunched || request.VerticalVelocity)
    {
        ResetSmallDrop();
        return;
    }
    if (m_IsGrounded && !step.m_IsGrounded)
    {
        // 落下の動作を出すかは、離れた時に真下の床までの高さで決める。落ちた高さを待つと、本当の落下まで遅れて見える。
        float groundHeight = 0.0f;
        m_DropStartY = startFootY;
        m_IsInSmallDrop = step.FindWalkableGround(step.m_Position, startFootY - kSmallDropHeight, startFootY, groundHeight);
        return;
    }
    // 見つけた床を通り過ぎた時も含め、小さな段差より深く落ちたら通常の落下にする。
    if (m_DropStartY && *m_DropStartY - step.m_Position.y > kSmallDropHeight)
    {
        ResetSmallDrop();
    }
}

void CharacterMovementComponent::ResetSmallDrop()
{
    m_DropStartY.reset();
    m_IsInSmallDrop = false;
}

// 解いた結果を Transform と保持する状態へ書き戻し、着地を判定する。
void CharacterMovementComponent::CommitStep(ObjectBase& object, const MovementStep& step, float deltaTime)
{
    object.SetWorldPosition(step.m_Position);
    m_Capsule = step.BuildCapsuleAt(step.m_Position);
    m_Velocity = step.m_Velocity;
    m_SlopeSlideVelocity = step.m_SlopeSlideVelocity;
    m_IsOnSteepSlope = step.m_IsOnSteepSlope;
    m_SteepSlideSpeed = step.m_SteepSlideSpeed;
    // 出生時は除き、同じフレームに再び移動しても最初の着地位置を残す。
    // m_DropStartY が残っていれば小さな段差しか落ちていないので、着地として知らせない。
    const bool hasLanded = m_IsPhysicsFrameAvailable && !m_IsGrounded && step.m_IsGrounded && !m_DropStartY;
    if (hasLanded && !m_LandingPositionThisFrame.has_value())
    {
        m_LandingPositionThisFrame = step.m_Position;
    }
    m_IsPhysicsFrameAvailable = m_IsPhysicsFrameAvailable || deltaTime > 0.0f;
    m_IsGrounded = step.m_IsGrounded;
    if (m_IsGrounded)
    {
        ResetSmallDrop();
    }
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
#if defined(_DEBUG)
    const int debugWallSource = MovementDebug::s_LastWallSource;
#endif
    if (m_IsGrounded && TryStepMovement(startPosition, isWallContactPresent))
    {
        MOVEMENT_DEBUG(++MovementDebug::s_Current.StepUps);
        return;
    }
    if (!isWallContactPresent)
    {
        return;
    }
#if defined(_DEBUG)
    if (MovementDebug::s_IsRecording)
    {
        ++(debugWallSource == 2 ? MovementDebug::s_Current.HorizontalSteepWalls : MovementDebug::s_Current.HorizontalCapsuleWalls);
        MovementDebug::s_Current.HorizontalWallNormal = contact.Normal;
        MovementDebug::s_Current.HorizontalWallDepth = contact.PenetrationDepth;
    }
#endif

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

    // 上昇中の横移動は、高さを変えずに天井の手前で止める。
    if (!m_IsGrounded && m_Velocity.y <= 0.0f)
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
    MOVEMENT_DEBUG(++MovementDebug::s_Current.CeilingReverts; MovementDebug::s_Current.CeilingNormal = contact.Normal);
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
    const bool wasGrounded = m_IsGrounded;
    const bool wasOnSteepSlope = m_IsOnSteepSlope;
    const bool isPreviouslySupported = m_IsGrounded || m_IsOnSteepSlope;
    // 足場にいた時は、この間の水平移動で歩ける最も急な坂を上り下りした分まで追従する。全種類の地面で共通。
    // 空中でも上る分だけは追う。速く吹き飛んで坂へ横から入ると、足が坂の面より下に沈んで見失い、坂を通り抜けるため。
    const float slopeRise = m_HorizontalTravel * kWalkableSlopeTangent;
    const float followDistance = isPreviouslySupported ? slopeRise : 0.0f;
    m_HorizontalTravel = 0.0f;
    m_Position.y += velocity.y * deltaTime;

    const bool isRising = velocity.y > 0.0f;
    CollisionContact contact{};
    if (isRising && FindCeilingContact(BuildCapsuleAt(m_Position), contact))
    {
#if defined(_DEBUG)
        if (MovementDebug::s_IsRecording)
        {
            ++MovementDebug::s_Latched.CeilingHits;
            MovementDebug::s_Latched.CeilingNormal = contact.Normal;
            MovementDebug::s_Latched.CeilingVelocityY = velocity.y;
            MovementDebug::s_Latched.CeilingFootY = m_Position.y;
        }
#endif

        m_Position.y += (contact.PenetrationDepth + kCollisionSkinWidth) / contact.Normal.y;
        velocity.y = 0.0f;
    }

    if (FindWallContact(BuildCapsuleAt(m_Position), Vector3::Zero, contact))
    {
        Vector3 wallNormal(contact.Normal.x, 0.0f, contact.Normal.z);
        if (wallNormal.LengthSquared() > 1.0e-6f)
        {
#if defined(_DEBUG)
            if (MovementDebug::s_IsRecording)
            {
                ++MovementDebug::s_Current.VerticalWallPushes;
                MovementDebug::s_Current.VerticalWallSource = MovementDebug::s_LastWallSource;
                MovementDebug::s_Current.VerticalWallNormal = contact.Normal;
                MovementDebug::s_Current.VerticalWallDepth = contact.PenetrationDepth;
            }
#endif
            wallNormal.Normalize();
            m_Position += wallNormal * (contact.PenetrationDepth + kCollisionSkinWidth);
            const float intoWall = velocity.Dot(wallNormal);
            if (intoWall < 0.0f)
            {
                velocity -= wallNormal * intoWall;
            }
        }
    }

    // 上昇中に横から歩ける坂へ入ったら、上昇は続けたまま足を坂の面まで持ち上げる。
    float liftedHeight = 0.0f;
    if (isRising && slopeRise > 0.0f &&
        FindWalkableGround(m_Position, m_Position.y, m_Position.y + slopeRise + 0.05f, liftedHeight))
    {
        m_Position.y = liftedHeight;
    }

    // 壁の判定までは前の接地・滑落状態を使う（急斜面の壁を立っている面から判定するため）。
    m_IsGrounded = false;
    m_IsOnSteepSlope = false;
    if (!isRising)
    {
        const float minY = m_Position.y - followDistance - 0.02f;
        const float maxY = previousY + slopeRise + 0.05f;
        std::optional<float> previousAirFootY;
        if (!isPreviouslySupported)
        {
            previousAirFootY = previousY;
        }
        GroundSurface ground = FindGround(m_Position, minY, maxY, previousAirFootY);
        // 高度場の下は通れない。めり込みは実際の上下移動だけで戻す。
        for (const Collider& collider : GetTerrainAround(BuildCapsuleAt(m_Position)).Terrain)
        {
            float height = 0.0f;
            Vector3 normal = Vector3::Up;
            if (collider.shape == ColliderShape::Heightfield &&
                FindHeightfieldSurface(collider.heightfield, m_Position, height, normal) && height > m_Position.y)
            {
                ground.Consider(height, normal);
            }
        }
        // 歩ける面より高い急斜面に乗った時は、接地ではなく滑落として扱う。
        if (ground.IsSteepSupport())
        {
#if defined(_DEBUG)
            if (MovementDebug::s_IsRecording && !isPreviouslySupported)
            {
                ++MovementDebug::s_Latched.SteepEntries;
                MovementDebug::s_Latched.SteepEntryVelocityY = velocity.y;
                MovementDebug::s_Latched.SteepEntryFootY = *ground.SteepHeight;
                MovementDebug::s_Latched.SteepEntryNormalY = ground.SteepNormal.y;
            }
#endif
            if (!wasOnSteepSlope)
            {
                // 空中や歩ける面から乗った時は、その時の落下の速さのまま斜面へ向きを変える。
                m_SteepSlideSpeed = std::max(-velocity.y, 0.0f);
            }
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
        else if (wasGrounded)
        {
            // 歩いて越えられる高さの段なら、落下させずに下の床へ載せる。
            // TryStepMovement は、下ろした先で段の側面に触れる時や壁に沿って動いた時に下りないので、ここで拾う。
            // 側面への食い込みは、次の小ステップから上の壁の押し出しで戻る。
            float stepHeight = 0.0f;
            if (FindWalkableGround(m_Position, previousY - kMaxStepHeight - kCollisionSkinWidth, previousY, stepHeight))
            {
                m_Position.y = stepHeight;
                velocity.y = 0.0f;
                m_IsGrounded = true;
            }
        }
    }
}

// 急斜面に乗っている間は自由落下させず、斜面に沿って下らせる。乗った時の落下の速さから、重力の斜面方向の成分で上限まで加速する。
void CharacterMovementComponent::MovementStep::ApplySteepSlide(float deltaTime, float gravity, std::optional<float> maxDescentSpeed)
{
    m_SlopeSlideVelocity = Vector3::Zero;
    if (!m_IsOnSteepSlope)
    {
        m_SteepSlideSpeed = 0.0f;
        return;
    }
    if (deltaTime <= 0.0f)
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
    m_SteepSlideSpeed = std::min(m_SteepSlideSpeed - gravity * -slideDirection.y * deltaTime, kSteepSlopeSlideSpeed);
    float slideSpeed = m_SteepSlideSpeed;
    if (maxDescentSpeed && slideDirection.y < 0.0f)
    {
        // 斜面に沿った向きのまま速さを落とし、下向き成分を上限に合わせる。
        slideSpeed = std::min(slideSpeed, *maxDescentSpeed / -slideDirection.y);
    }
    const Vector3 slideVelocity = slideDirection * slideSpeed;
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
    if (m_IsGrounded || m_IsOnSteepSlope || m_Velocity.y > 0.0f)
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
        // 起点が歩ける面でなければ（急斜面に乗っていた等）崖際ではない。取り消すと接地扱いで急斜面に留め続けるので、結果をそのまま使う。
        float groundHeight = 0.0f;
        if (!FindWalkableGround(startPosition, startPosition.y - kGroundProbeDistance,
                startPosition.y + kGroundProbeDistance, groundHeight))
        {
            return;
        }
        // 崖際の予測地点に地面がなければ、この小ステップを取り消す。
        MOVEMENT_DEBUG(++MovementDebug::s_Current.LedgeReverts);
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

const StageCollisionData& CharacterMovementComponent::MovementStep::GetTerrainAround(
    const BoundingCapsule& capsule, const Vector3& displacement) const
{
    // 膠囊は常に直立する。許容差の分も漏らさないよう、押し出し幅だけ広げる。
    return m_NearbyTerrain.Get(m_Collision, capsule.StartPoint,
        capsule.Radius + Horizontal(displacement).Length() + kCollisionSkinWidth);
}

bool CharacterMovementComponent::MovementStep::FindWallContact(
    const BoundingCapsule& capsule,
    const Vector3& horizontalDisplacement,
    CollisionContact& outContact) const
{
    DeepestContact deepest;
    CollisionContact contact{};
    MOVEMENT_DEBUG(MovementDebug::s_LastWallSource = 0);
    if (FindCapsuleWallContact(capsule, horizontalDisplacement, contact))
    {
        deepest.Consider(contact);
        MOVEMENT_DEBUG(MovementDebug::s_LastWallSource = 1);
    }
    if (FindSteepWallContact(capsule, horizontalDisplacement, contact))
    {
        const bool isDeeper = !deepest.IsFound || contact.PenetrationDepth > deepest.Penetration;
        deepest.Consider(contact);
        MOVEMENT_DEBUG(if (isDeeper) MovementDebug::s_LastWallSource = 2);
        (void)isDeeper;
    }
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
    for (const Collider& collider : GetTerrainAround(capsule, horizontalDisplacement).Terrain)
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
    const StageCollisionData& terrain = GetTerrainAround(capsule, horizontalDisplacement);

    // 足場がある時は足を立っている面の上の円盤（足元 9 点）、ない時は足元の一点として扱う。
    // 空中で円盤にすると、坂の上側の点に押され続けて着地できないため。
    const bool isSupported = m_IsGrounded || m_IsOnSteepSlope;
    Vector3 supportNormal = Vector3::Up;
    float supportStartY = footY;
    if (isSupported)
    {
        const EnvironmentSurfaceQuery::SampleHits startHits =
            EnvironmentSurfaceQuery::CastDownSamples(terrain, {&start, 1}, topY, lowestY);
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
    const EnvironmentSurfaceQuery::SampleHits hits = EnvironmentSurfaceQuery::CastDownSamples(terrain, feet, topY, lowestY);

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

// 頭の球だけを調べる。箱や円柱の角は、半径分広げた形ではなく実際の表面までの距離で判定する。
bool CharacterMovementComponent::MovementStep::FindCeilingContact(const BoundingCapsule& capsule, CollisionContact& outContact) const
{
    const Vector3& headCenter = (capsule.StartPoint.y > capsule.EndPoint.y) ? capsule.StartPoint : capsule.EndPoint;
    const BoundingCapsule head{headCenter, headCenter, capsule.Radius};
    const float radiusSquared = head.Radius * head.Radius;
    DeepestContact deepest;
    for (const Collider& collider : GetTerrainAround(head).Terrain)
    {
        std::optional<Vector3> closestPoint;
        if (collider.shape == ColliderShape::OBB)
        {
            closestPoint.emplace();
            ClosestPtPointOBB(headCenter, collider.obb, *closestPoint);
        }
        else if (collider.shape == ColliderShape::Cylinder)
        {
            const BoundingCylinder& cylinder = collider.cylinder;
            const float halfHeight = cylinder.Height * 0.5f;
            const float closestY = std::clamp(headCenter.y, cylinder.Center.y - halfHeight, cylinder.Center.y + halfHeight);
            Vector3 radial = Horizontal(headCenter - cylinder.Center);
            const float radialDistance = radial.Length();
            if (radialDistance > cylinder.Radius)
            {
                radial *= cylinder.Radius / radialDistance;
            }
            closestPoint = Vector3(cylinder.Center.x + radial.x, closestY, cylinder.Center.z + radial.z);
        }

        if (closestPoint)
        {
            const Vector3 offset = headCenter - *closestPoint;
            const float distanceSquared = offset.LengthSquared();
            if (distanceSquared > radiusSquared) continue;

            if (distanceSquared > 0.0f)
            {
                const float distance = std::sqrt(distanceSquared);
                const Vector3 normal = offset / distance;
                if (normal.y <= -kCeilingNormalThreshold)
                {
                    deepest.Consider({normal, head.Radius - distance});
                }
                continue;
            }
        }

        // 球の中心が形状の中にあるときは、既存の面の押し出しを使う。
        CollisionContact contact{};
        if (GetTerrainCapsuleContact(head, Vector3::Zero, collider, -1.0f, -kCeilingNormalThreshold, contact) &&
            contact.Normal.y <= -kCeilingNormalThreshold)
        {
            deepest.Consider(contact);
        }
    }

    outContact = deepest.Contact;
    return deepest.IsFound;
}

CharacterMovementComponent::MovementStep::GroundSurface CharacterMovementComponent::MovementStep::FindGround(
    const Vector3& position, float minY, float maxY, std::optional<float> previousAirFootY) const
{
    const BoundingCapsule capsule = BuildCapsuleAt(position);
    const float headY = std::max(capsule.StartPoint.y, capsule.EndPoint.y) + capsule.Radius;
    const EnvironmentSurfaceQuery::SamplePoints points = EnvironmentSurfaceQuery::BuildSamplePoints(
        position, Vector3(1.0f, 0.0f, 0.0f), Vector3(0.0f, 0.0f, 1.0f), capsule.Radius);

    GroundSurface ground;
    const float topY = std::min(headY, maxY);
    EnvironmentSurfaceQuery::VisitDownSampleHits(GetTerrainAround(capsule), points, topY, minY,
        [&](const Collider&, const EnvironmentSurfaceQuery::ShapeHits& hits)
        {
            // 中心に当たった面を、この形状の足場として判定する。高さ範囲外なら何もしない。
            const auto considerCenter = [&]()
            {
                if (!hits.InRange.front()) return;

                const EnvironmentSurfaceQuery::SurfaceHit& center = *hits.InRange.front();
                const bool isWalkable = center.Normal.y >= kWalkableNormalY;
                // 空中から急斜面に乗るのは、足の中心がその面を通ったときだけ。
                const bool hasCrossed = previousAirFootY && center.Height >= position.y - kCollisionSkinWidth &&
                    center.Height <= *previousAirFootY + kCollisionSkinWidth;
                if (center.Normal.y > kVerticalFaceNormalY && (isWalkable || !previousAirFootY || hasCrossed))
                {
                    ground.Consider(center.Height, center.Normal);
                }
            };
            // 中心に面があれば、周囲の点では支えない。
            // 傾いた箱の側面だけは例外。縁から出た中心がそこに当たるので、傾いていない箱と同じく先に上面の縁を調べる。
            const bool isCenterOnSideFace = hits.FirstPoint && hits.FirstPoint->Normal.y < kSideFaceNormalY;
            if (hits.FirstPoint && !isCenterOnSideFace)
            {
                considerCenter();
                return;
            }

            // 中心が形状の外か側面の上にある場合だけ、縁で支えられるか調べる。
            struct EdgeSupport
            {
                int Count = 0;
                bool IsWithinStep = false;
                std::optional<EnvironmentSurfaceQuery::SurfaceHit> Highest;

                bool HasSupport() const { return Highest && (Count >= kMinimumSupportSamples || IsWithinStep); }
            };
            EdgeSupport walkable;
            EdgeSupport steep;
            for (const auto& hit : hits.InRange)
            {
                if (!hit || hit->Normal.y < kSideFaceNormalY) continue;

                const bool isWalkable = hit->Normal.y >= kWalkableNormalY;
                if (!isWalkable && previousAirFootY) continue;

                EdgeSupport& support = isWalkable ? walkable : steep;
                ++support.Count;
                support.IsWithinStep |= std::abs(hit->Height - position.y) <= kMaxStepHeight + kCollisionSkinWidth;
                if (!support.Highest || hit->Height > support.Highest->Height)
                {
                    support.Highest = hit;
                }
            }

            if (walkable.HasSupport())
            {
                ground.Consider(walkable.Highest->Height, walkable.Highest->Normal);
            }
            if (isCenterOnSideFace)
            {
                // 上面の縁で支えられなければ、側面を滑り落ちる足場として扱う。
                if (!walkable.HasSupport())
                {
                    considerCenter();
                }
                return;
            }
            if (steep.HasSupport())
            {
                ground.Consider(steep.Highest->Height, steep.Highest->Normal);
            }
        });

    return ground;
}

bool CharacterMovementComponent::MovementStep::FindWalkableGround(const Vector3& position, float minY, float maxY, float& outHeight) const
{
    const GroundSurface ground = FindGround(position, minY, maxY);
    if (!ground.WalkableHeight || ground.IsSteepSupport()) return false;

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

std::optional<Vector3> CharacterMovementComponent::FindRailPathPoint(const Vector3& position) const
{
    const std::vector<Vector3>& points = m_AreaSettings.RailPathPoints;
    if (points.size() < 2) return std::nullopt;

    return FindRailPathLocation(points, position).Position;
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
