#include "Scene/LightingBlender.h"

#include <algorithm>
#include <cmath>

using DirectX::SimpleMath::Color;
using DirectX::SimpleMath::Vector3;
using DirectX::SimpleMath::Vector4;

namespace
{
    float LerpFloat(float from, float to, float t)
    {
        return from + (to - from) * t;
    }

    ToonAreaSettings LerpToon(const ToonAreaSettings& from, const ToonAreaSettings& to, float t)
    {
        ToonAreaSettings result;
        result.ShadowColor = Color::Lerp(from.ShadowColor, to.ShadowColor, t);
        result.ShadowThreshold = LerpFloat(from.ShadowThreshold, to.ShadowThreshold, t);
        result.ShadowSmoothness = LerpFloat(from.ShadowSmoothness, to.ShadowSmoothness, t);
        result.MinLight = LerpFloat(from.MinLight, to.MinLight, t);
        // 二値の切り替えは中間値を持たないため、半分で切り替える。
        result.IsTwoToneEnabled = (t < 0.5f) ? from.IsTwoToneEnabled : to.IsTwoToneEnabled;
        return result;
    }

    std::optional<DistanceFogSettings> LerpFog(
        const std::optional<DistanceFogSettings>& from, const std::optional<DistanceFogSettings>& to, float t)
    {
        if (!from && !to) return std::nullopt;

        DistanceFogSettings a = from ? *from : *to;
        DistanceFogSettings b = to ? *to : *from;
        if (!from)
        {
            a.Strength = 0.0f;
            a.DustStrength = 0.0f;
        }
        if (!to)
        {
            b.Strength = 0.0f;
            b.DustStrength = 0.0f;
        }
        DistanceFogSettings result = a;
        result.Start = LerpFloat(a.Start, b.Start, t);
        result.End = LerpFloat(a.End, b.End, t);
        result.Strength = LerpFloat(a.Strength, b.Strength, t);
        result.DustStrength = LerpFloat(a.DustStrength, b.DustStrength, t);
        // shortcut: 模様の細かさが違う組の間では、漸変中に砂塵の模様が少し流れる。目立つようなら細かさは切り替え時に固定する。
        result.DustScale = LerpFloat(a.DustScale, b.DustScale, t);
        result.DustSpeed = LerpFloat(a.DustSpeed, b.DustSpeed, t);
        return result;
    }

    std::optional<DustVeilSettings> LerpVeil(
        const std::optional<DustVeilSettings>& from, const std::optional<DustVeilSettings>& to, float t)
    {
        if (!from && !to) return std::nullopt;

        DustVeilSettings a = from ? *from : *to;
        DustVeilSettings b = to ? *to : *from;
        if (!from)
        {
            a.Strength = 0.0f;
        }
        if (!to)
        {
            b.Strength = 0.0f;
        }
        DustVeilSettings result = a;
        result.Color = Vector3::Lerp(a.Color, b.Color, t);
        result.Strength = LerpFloat(a.Strength, b.Strength, t);
        result.Height = LerpFloat(a.Height, b.Height, t);
        result.Start = LerpFloat(a.Start, b.Start, t);
        result.StreakScale = LerpFloat(a.StreakScale, b.StreakScale, t);
        result.Speed = LerpFloat(a.Speed, b.Speed, t);
        return result;
    }
}

// ===== 毎フレーム =====

void LightingBlender::Update(float deltaTime)
{
    if (m_IsBlending && std::isfinite(deltaTime) && deltaTime > 0.0f)
    {
        m_ElapsedSeconds = std::min(m_ElapsedSeconds + deltaTime, m_DurationSeconds);
        const float progress = m_ElapsedSeconds / m_DurationSeconds;
        const float t = progress * progress * (3.0f - 2.0f * progress);
        m_Current = Lerp(m_From, m_Target, t);
        if (m_ElapsedSeconds >= m_DurationSeconds)
        {
            m_Current = m_Target;
            m_IsBlending = false;
        }
    }
}

// ===== 終了 =====

void LightingBlender::Reset(const AreaLightingSettings& lighting)
{
    m_Target = lighting;
    m_Current = lighting;
    m_IsBlending = false;
}

// ===== 細部 =====

void LightingBlender::BlendTo(const AreaLightingSettings& target, float seconds)
{
    if (!std::isfinite(seconds) || seconds <= 0.0f)
    {
        Reset(target);
        return;
    }
    // 漸変の途中でも、今見えている値から続ける。
    m_From = m_Current;
    m_Target = target;
    m_ElapsedSeconds = 0.0f;
    m_DurationSeconds = seconds;
    m_IsBlending = true;
}

AreaLightingSettings LightingBlender::Lerp(const AreaLightingSettings& from, const AreaLightingSettings& to, float t)
{
    AreaLightingSettings result;
    result.Directional.Ambient = Color::Lerp(from.Directional.Ambient, to.Directional.Ambient, t);
    result.Directional.Diffuse = Color::Lerp(from.Directional.Diffuse, to.Directional.Diffuse, t);
    // 向きは長さ 1 に戻す。正反対の向きで長さが消える場合は目標の向きを使う。
    Vector3 direction = Vector3::Lerp(Vector3(from.Directional.Direction), Vector3(to.Directional.Direction), t);
    if (direction.LengthSquared() > 1.0e-6f)
    {
        direction.Normalize();
        result.Directional.Direction = Vector4(direction.x, direction.y, direction.z, 0.0f);
    }
    else
    {
        result.Directional.Direction = to.Directional.Direction;
    }
    result.Toon.BodyToon = LerpToon(from.Toon.BodyToon, to.Toon.BodyToon, t);
    result.Toon.FaceToon = LerpToon(from.Toon.FaceToon, to.Toon.FaceToon, t);
    result.DistanceFog = LerpFog(from.DistanceFog, to.DistanceFog, t);
    result.DustVeil = LerpVeil(from.DustVeil, to.DustVeil, t);
    return result;
}
