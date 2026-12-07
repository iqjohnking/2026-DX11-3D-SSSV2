#pragma once

#include <array>
#include <functional>
#include <optional>
#include <span>
#include "Collision/StageCollisionData.h"

/// ワールド座標の地形形状へ鉛直線を下ろし、足元の面を返す。オブジェクト・入力は参照しない。
/// 面の役割（歩ける面・急斜面）は呼び出し側が法線で決める。形状の種類で分けない。
namespace EnvironmentSurfaceQuery
{
    constexpr std::size_t kSampleCount = 9;
    using SamplePoints = std::array<Vector3, kSampleCount>;
    /// ワールド座標上の命中点、高さ、上向きの面の法線。
    struct SurfaceHit
    {
        Vector3 Position = Vector3::Zero;
        Vector3 Normal = Vector3::Up;
        float Height = 0.0f;
    };
    /// 中心と、axisX・axisZ で作る平面上の円周 8 点。両軸は直交する単位ベクトルを渡す。
    SamplePoints BuildSamplePoints(
        const Vector3& center,
        const Vector3& axisX,
        const Vector3& axisZ,
        float radius);

    /// 鉛直線を topY から bottomY まで下ろし、最初に当たる上向きの面を返す。
    /// 形状の上端が topY より上（topY が中に埋まっている）なら当たりなし。球・カプセルは地形にしない。
    /// @param[in] collider 調べる地形形状。
    /// @param[in] position 問い合わせ点のワールド X/Z。
    /// @param[in] topY 検索の上端をワールド Y で指定する。
    /// @param[in] bottomY 検索の下端をワールド Y で指定する。
    /// @param[out] outHit 命中時にだけ、面の座標、高さと法線を格納する。
    /// @return 上下端を含む指定範囲で面に当たったときに true。
    bool CastDown(const Collider& collider, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit);
    /// 一つの標本点の命中結果。Source は問い合わせ元の地形の写しを借用する。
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
    /// 指定範囲に一つでも当たった形状を渡す。範囲外の面は、他の形状の当たりを隠さない。
    void VisitDownSampleHits(const StageCollisionData& collision, std::span<const Vector3> points, float topY, float bottomY,
        const std::function<void(const Collider&, const ShapeHits&)>& visit);
    /// kSampleCount 以下の各点で、指定高さ範囲内の最も高い面とその形状を返す。
    SampleHits CastDownSamples(const StageCollisionData& collision, std::span<const Vector3> points, float topY, float bottomY);
    /// 一点だけの CastDownSamples。
    bool CastDown(const StageCollisionData& collision, const Vector3& position, float topY, float bottomY, SurfaceHit& outHit);
    /// Debug 用。箱・円柱・Ramp の CastDown が線分判定と一致するかを assert で確かめる。
    void DebugVerifyCastDown(const StageCollisionData& collision);
}
