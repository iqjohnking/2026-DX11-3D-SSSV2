#pragma once

#include <array>
#include <functional>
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
    struct ShapeHits
    {
        std::array<std::optional<SurfaceHit>, kSampleCount> InRange{};
        // 先頭点の真下に面があるか。高さ範囲外の面も含む。
        bool HasSurfaceAtFirstPoint = false;
    };
    // 指定範囲に一つでも当たった形状を渡す。範囲外の面は、他の形状の当たりを隠さない。
    void VisitDownSampleHits(const StageCollisionData& collision, std::span<const Vector3> points, float topY, float bottomY,
        const std::function<void(const Collider&, const ShapeHits&)>& visit);
    // 各点（最大 kSampleCount 点）で最も高い面と、その形状を返す。
    SampleHits CastDownSamples(const StageCollisionData& collision, std::span<const Vector3> points, float topY, float bottomY);
    // 一点だけの CastDownSamples。
    bool CastDown(const StageCollisionData& collision, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit);
    // Debug 用。箱・円柱・Ramp の CastDown が線分判定と一致するかを assert で確かめる。
    void DebugVerifyCastDown(const StageCollisionData& collision);
}
