/// @file
/// @brief 地形とキャラクターが共用する形状、距離、交差、接触の計算。

#pragma once

#include <array>
#include <vector>

#include <SimpleMath.h>

using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;



/// 始点と方向で表す無限直線。
struct Line
{
    Vector3 Point = Vector3(0.0f, 0.0f, 0.0f);
    Vector3 Direction = Vector3(0.0f, 0.0f, 1.0f);
};

/// 始点と終点で表す有限区間。
struct Segment
{
    Vector3 StartPoint = Vector3(0.0f, 0.0f, 0.0f);
    Vector3 EndPoint = Vector3(0.0f, 0.0f, 0.0f);
};

struct CollisionPlane
{
    Vector3 Point = Vector3(0.0f, 0.0f, 0.0f);
    Vector3 Normal = Vector3(0.0f, 1.0f, 0.0f);
    bool operator==(const CollisionPlane&) const = default;
};

struct CollisionBoundingSphere
{
    Vector3 Center = Vector3(0.0f, 0.0f, 0.0f);
    float Radius = 0.0f;
};

struct BoundingBoxAABB
{
    Vector3 Min = Vector3(0.0f, 0.0f, 0.0f);
    Vector3 Max = Vector3(0.0f, 0.0f, 0.0f);
};

/// 中心、各軸の向き、各軸の全長で表す直方体。
struct BoundingBoxOBB
{
    Vector3 Center = Vector3(0.0f, 0.0f, 0.0f);
    Vector3 WorldCenter = Vector3(0.0f, 0.0f, 0.0f);

    Vector3 AxisX = Vector3(1.0f, 0.0f, 0.0f);
    Vector3 AxisY = Vector3(0.0f, 1.0f, 0.0f);
    Vector3 AxisZ = Vector3(0.0f, 0.0f, 1.0f);

    float LengthX = 0.0f;
    float LengthY = 0.0f;
    float LengthZ = 0.0f;
    bool operator==(const BoundingBoxOBB&) const = default;
};

struct BoundingCapsule
{
    Vector3 StartPoint = Vector3(0.0f, 0.0f, 0.0f);
    Vector3 EndPoint = Vector3(0.0f, 0.0f, 0.0f);
    float Radius = 0.0f;
};

/// 世界 Y 軸を向く有限円柱。
struct BoundingCylinder
{
    Vector3 Center = Vector3(0.0f, 0.0f, 0.0f);
    float Radius = 0.0f;
    float Height = 0.0f;
    bool operator==(const BoundingCylinder&) const = default;
};

/// 法線は相手形状からカプセルへの押し出し方向を表す。
struct CollisionContact
{
    Vector3 Normal = Vector3(0.0f, 0.0f, 0.0f);
    float PenetrationDepth = 0.0f;
};

struct RampCollider
{
    static constexpr std::size_t VertexCount = 8;
    static constexpr std::size_t PlaneCount = 6;
    BoundingBoxOBB BroadPhaseBounds{};
    Vector3 BasePosition{};
    float Width = 1.0f;
    float Height = 1.0f;
    float BottomLength = 1.0f;
    float TopLength = 0.5f;
    float TopPosition = 1.0f;
    std::array<Vector3, VertexCount> Vertices{};
    std::array<CollisionPlane, PlaneCount> Planes{};
    bool operator==(const RampCollider&) const = default;
};

struct QuadCollider
{
    std::array<Vector3, 4> Corners{};
    bool operator==(const QuadCollider&) const = default;
};

// ===== 形状を作る =====
BoundingBoxAABB SetAABB(const Vector3& centerPosition, float width, float height, float depth);
BoundingBoxOBB SetOBB(const Vector3& rotation, const Vector3& centerPosition, float width, float height, float depth);
BoundingBoxOBB SetOBB(const Matrix& rotation, const Vector3& centerPosition, float width, float height, float depth);
BoundingBoxOBB SetOBBFromAABB(
    const BoundingBoxAABB& localAABB,
    const Vector3& position,
    const Vector3& rotation,
    const Vector3& scale = Vector3(1.0f, 1.0f, 1.0f));
// rotation と yaw は元プロジェクトと同じラジアン単位。
RampCollider SetRamp(
    const Vector3& basePosition,
    float yaw,
    float width,
    float height,
    float bottomLength,
    float topLength,
    float topPosition);
RampCollider SetRamp(
    const Vector3& basePosition,
    const Matrix& rotation,
    float width,
    float height,
    float bottomLength,
    float topLength,
    float topPosition);
/// 上面の幅と奥行きがともにゼロなら四角錐。斜面と同じ頂点・平面の並びで判定する。
RampCollider SetFrustum(
    const Vector3& basePosition,
    const Matrix& rotation,
    float width,
    float height,
    float bottomLength,
    float topWidth,
    float topLength,
    float topPosition = 0.5f);
BoundingBoxAABB CalcAABB(const std::vector<Vector3>& vertices);
BoundingBoxAABB CalcAABB(const std::vector<Vector3>& vertices, const Matrix& worldMatrix);
BoundingBoxAABB TransformAABB(const BoundingBoxAABB& localAABB, const Matrix& worldMatrix);
CollisionBoundingSphere CalcBoundingSphere(const std::vector<Vector3>& vertices);
CollisionBoundingSphere CalcBoundingSphere(const std::vector<Vector3>& vertices, const Matrix& worldMatrix);
std::vector<Vector3> GetCorners(const BoundingBoxAABB& box);
std::vector<Vector3> GetCornersOBB(const BoundingBoxOBB& obb);

// ===== 点・線分との距離と最近点 =====
/// 線分の両端から延長した直線への距離。最近点の係数 t は 0～1 に制限しない。
float CalcPointLineDist(const Vector3& point, const Segment& segment, Vector3& intersectionPoint, float& t);
/// 有限線分への距離。最近点の係数 t は 0～1 の範囲。
float CalcPointSegmentDist(const Vector3& point, const Segment& segment, Vector3& intersectionPoint, float& t);
float ClosestPtSegmentSegment(const Segment& seg1, const Segment& seg2, float& s, float& t, Vector3& p1, Vector3& p2);
float SignedDistancePointPlane(const Vector3& point, const CollisionPlane& plane);
void ClosestPtPointAABB(const Vector3& point, const BoundingBoxAABB& aabb, Vector3& answer);
float SqDistPointAABB(const Vector3& point, const BoundingBoxAABB& aabb);
void ClosestPtPointOBB(const Vector3& point, const BoundingBoxOBB& obb, Vector3& answer);
float DistPointOBB(const Vector3& point, const BoundingBoxOBB& obb);

// ===== 形状どうしの重なり =====
bool IsCollisionSphere(const CollisionBoundingSphere& p1, const CollisionBoundingSphere& p2);
bool IsCollisionAABB(const BoundingBoxAABB& p1, const BoundingBoxAABB& p2);
bool IsCollisionSphereAABB(const CollisionBoundingSphere& sphere, const BoundingBoxAABB& aabb);
bool IsCollisionSphereOBB(const CollisionBoundingSphere& sphere, const BoundingBoxOBB& obb);
bool IsCollisionOBB(const BoundingBoxOBB& obbA, const BoundingBoxOBB& obbB);
bool IsCollisionCapsule(const BoundingCapsule& caps1, const BoundingCapsule& caps2);
bool IsCollisionSphereCapsule(const CollisionBoundingSphere& sphere, const BoundingCapsule& capsule);
bool IsCollisionCylinder(const BoundingCylinder& cylinderA, const BoundingCylinder& cylinderB);
bool IsCollisionSphereCylinder(const CollisionBoundingSphere& sphere, const BoundingCylinder& cylinder);
bool IsCollisionCapsuleCylinderApprox(const BoundingCapsule& capsule, const BoundingCylinder& cylinder);
bool IsCollisionCapsuleAABBApprox(const BoundingCapsule& capsule, const BoundingBoxAABB& aabb);
bool IsCollisionCapsuleOBBApprox(const BoundingCapsule& capsule, const BoundingBoxOBB& obb);
bool IsCollisionCapsuleQuad(const BoundingCapsule& capsule, const QuadCollider& quad);
bool IsCollisionSphereQuad(const CollisionBoundingSphere& sphere, const QuadCollider& quad);

// ===== 平面との重なり =====
bool IsCollisionSpherePlane(const CollisionBoundingSphere& sphere, const CollisionPlane& plane);
bool IsCollisionAABBPlane(const BoundingBoxAABB& aabb, const CollisionPlane& plane);
bool IsCollisionOBBPlane(const BoundingBoxOBB& obb, const CollisionPlane& plane);
bool IsCollisionCapsulePlane(const BoundingCapsule& capsule, const CollisionPlane& plane);

// ===== 線分との交差（射線・視線） =====
bool CollisionSegmentSphere(const Segment& segment, const CollisionBoundingSphere& sphere, float* hitT = nullptr);
bool CollisionSegmentCapsule(const Segment& segment, const BoundingCapsule& capsule, float* hitT = nullptr);
bool CollisionSegmentAABB(const Segment& segment, const BoundingBoxAABB& aabb, float* hitT = nullptr);
bool CollisionSegmentOBB(const Segment& segment, const BoundingBoxOBB& obb, float* hitT = nullptr);
bool CollisionSegmentCylinder(const Segment& segment, const BoundingCylinder& cylinder, float* hitT = nullptr);
bool CollisionSegmentRamp(const Segment& segment, const RampCollider& ramp, float* hitT = nullptr);
bool CollisionSegmentQuad(
    const Segment& segment,
    const Vector3 corners[4],
    float* hitT = nullptr,
    Vector3* hitPoint = nullptr);
bool CollisionSegmentPlane(
    const Segment& segment,
    const CollisionPlane& plane,
    Vector3* hitPoint = nullptr,
    float* hitT = nullptr);

// ===== カプセルの接触（押し出し方向つき） =====
bool GetCapsuleOBBContact(const BoundingCapsule& capsule, const BoundingBoxOBB& obb, CollisionContact& outContact);
bool GetSweptCapsuleOBBEntryContact(
    const BoundingCapsule& capsule,
    const Vector3& displacement,
    const BoundingBoxOBB& obb,
    CollisionContact& outContact);
bool GetCapsuleCylinderContact(
    const BoundingCapsule& capsule,
    const BoundingCylinder& cylinder,
    CollisionContact& outContact);
bool GetSweptCapsuleCylinderEntryContact(
    const BoundingCapsule& capsule,
    const Vector3& displacement,
    const BoundingCylinder& cylinder,
    CollisionContact& outContact);
bool GetCapsuleRampContact(
    const BoundingCapsule& capsule,
    const RampCollider& ramp,
    CollisionContact& outContact,
    float minFaceNormalY = -1.0f,
    float maxFaceNormalY = 1.0f);
bool GetSweptCapsuleRampEntryContact(
    const BoundingCapsule& capsule,
    const Vector3& displacement,
    const RampCollider& ramp,
    CollisionContact& outContact,
    float minFaceNormalY = -1.0f,
    float maxFaceNormalY = 1.0f);
