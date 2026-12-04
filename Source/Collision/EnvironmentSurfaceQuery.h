#pragma once

#include <array>
#include <optional>
#include "Collision/StageCollisionData.h"

// ワールド座標の地形形状から、足元の高さと支持を計算する。オブジェクト・入力は参照しない。
namespace EnvironmentSurfaceQuery
{
    constexpr std::size_t kSampleCount = 9;
    using SamplePoints = std::array<Vector3, kSampleCount>;
    enum class SurfaceType { Terrain, Platform, Ramp };
    struct SurfaceHit
    {
        Vector3 Position = Vector3::Zero;
        Vector3 Normal = Vector3::Up;
        float Height = 0.0f;
        SurfaceType Type = SurfaceType::Terrain;
    };
    // 指定したワールド X/Z と高さ範囲にある最も高い上面を返す。
    bool FindSurface(
        const StageCollisionData& collision,
        const Vector3& worldPosition,
        float minY,
        float maxY,
        SurfaceHit& outHit,
        float minimumNormalY = 0.0f);
    SamplePoints BuildSamplePoints(
        const Vector3& center,
        const Vector3& axisX,
        const Vector3& axisZ,
        float radius);
    bool FindTerrainSurface(
        const QuadCollider& surface,
        const Vector3& worldPosition,
        float minY,
        float maxY,
        SurfaceHit& outHit);
    bool FindPlatformSupportBySamples(const BoundingBoxOBB& box, const Vector3& position, float sampleRadius,
        int minimumSamples, SurfaceHit& outHit);
    bool IsCylinderSupported(
        const BoundingCylinder& cylinder,
        const Vector3& position,
        float sampleRadius,
        int minimumSamples);
    bool FindCylinderTopSurface(const BoundingCylinder& cylinder, float minY, float maxY, SurfaceHit& outHit);
    bool FindRampSupportBySamples(
        const RampCollider& ramp,
        const Vector3& position,
        float sampleRadius,
        int minimumSamples,
        SurfaceHit& outHit);

    // 鉛直線を topY から bottomY まで下ろし、最初に当たる上向きの面を返す。
    // 形状の上端が topY より上（topY が中に埋まっている）なら当たりなし。
    // 高さ場は下が全部埋まっているので、topY より上でも bottomY 以上なら返す。球・カプセルは地形にしない。
    bool CastDown(const BoundingBoxOBB& box, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit);
    bool CastDown(const BoundingCylinder& cylinder, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit);
    bool CastDown(const RampCollider& ramp, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit);
    bool CastDown(const QuadCollider& surface, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit);
    bool CastDown(const HeightfieldCollider& field, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit);
    struct SampleHit
    {
        SurfaceHit Hit{};
        const void* Source = nullptr; // 当たった形状。同じ形状の点をまとめるために使う。
    };
    using SampleHits = std::array<std::optional<SampleHit>, kSampleCount>;
    // 各点で全地形の中から最初に当たる面（最も高い面）と、その形状を返す。
    SampleHits CastDownSamples(const StageCollisionData& collision, const SamplePoints& points, float topY, float bottomY);
    // Debug 用。箱・円柱・Ramp の CastDown が線分判定と一致するかを assert で確かめる。
    void DebugVerifyCastDown(const StageCollisionData& collision);
}
