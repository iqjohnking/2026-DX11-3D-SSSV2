#pragma once

#include <array>
#include <limits>
#include <optional>
#include <span>
#include "Collision/StageCollisionData.h"

// ワールド座標の地形形状へ鉛直線を下ろし、足元の面を返す。オブジェクト・入力は参照しない。
// 面の役割（歩ける面・急斜面）は呼び出し側が法線で決める。形状の種類で分けない。
namespace EnvironmentSurfaceQuery
{
    constexpr std::size_t kSampleCount = 9;
    using SamplePoints = std::array<Vector3, kSampleCount>;
    struct SurfaceHit
    {
        Vector3 Position = Vector3::Zero;
        Vector3 Normal = Vector3::Up;
        float Height = 0.0f;
    };
    // 中心と、半径 radius の円周上の 8 点。
    SamplePoints BuildSamplePoints(
        const Vector3& center,
        const Vector3& axisX,
        const Vector3& axisZ,
        float radius);

    // 鉛直線を topY から bottomY まで下ろし、最初に当たる上向きの面を返す。
    // 形状の上端が topY より上（topY が中に埋まっている）なら当たりなし。球・カプセルは地形にしない。
    bool CastDown(const Collider& collider, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit);
    struct SampleHit
    {
        SurfaceHit Hit{};
        const Collider* Source = nullptr; // 当たった形状。同じ形状の点をまとめるために使う。
    };
    using SampleHits = std::array<std::optional<SampleHit>, kSampleCount>;
    // 各点（最大 kSampleCount 点）で全地形の中から最初に当たる面（最も高い面）と、その形状を返す。
    // 厚みのない Quad だけは sheetTopY より上なら当たりにしない（体が面を突き抜けている時に下の床を隠さない）。
    SampleHits CastDownSamples(const StageCollisionData& collision, std::span<const Vector3> points, float topY, float bottomY,
        float sheetTopY = std::numeric_limits<float>::infinity());
    // 一点だけの CastDownSamples。
    bool CastDown(const StageCollisionData& collision, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit);
    // Debug 用。箱・円柱・Ramp の CastDown が線分判定と一致するかを assert で確かめる。
    void DebugVerifyCastDown(const StageCollisionData& collision);
}
