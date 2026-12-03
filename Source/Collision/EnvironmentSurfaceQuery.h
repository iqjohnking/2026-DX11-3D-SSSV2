#pragma once

#include <array>
#include <span>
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
    // coveringRamps の面より下に埋まった点は支持に数えない（屋根の下に隠れた箱の上面など）。
    bool FindPlatformSupportBySamples(const BoundingBoxOBB& box, const Vector3& position, float sampleRadius,
        int minimumSamples, SurfaceHit& outHit, std::span<const RampCollider> coveringRamps = {});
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
    bool FindRampSupportSurface(const RampCollider& ramp, const Vector3& worldPosition, SurfaceHit& outHit);
}
