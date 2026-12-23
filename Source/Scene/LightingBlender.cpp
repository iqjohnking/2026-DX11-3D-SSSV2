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
    const MoonlightSettings& a = from.Moonlight;
    const MoonlightSettings& b = to.Moonlight;
    MoonlightSettings& moon = result.Moonlight;
    const float yawDelta = std::remainder(b.MoonYawDegrees - a.MoonYawDegrees, 360.0f);
    moon.MoonYawDegrees = a.MoonYawDegrees + yawDelta * t;
    moon.MoonPitchDegrees = LerpFloat(a.MoonPitchDegrees, b.MoonPitchDegrees, t);
    moon.MoonIntensity = LerpFloat(a.MoonIntensity, b.MoonIntensity, t);
    moon.MoonColor = Vector3::Lerp(a.MoonColor, b.MoonColor, t);
    moon.NightAmbient = Vector3::Lerp(a.NightAmbient, b.NightAmbient, t);
    moon.NightShadow = Vector3::Lerp(a.NightShadow, b.NightShadow, t);
    return result;
}

float LightingBlender::GetDaylight(const DayNightSettings& cycle, const Vector4& direction)
{
    const float length = DirectX::SimpleMath::Vector3(direction).Length();
    if (length <= 1.0e-6f || cycle.StartDegrees <= cycle.NightDegrees) return 1.0f;

    const float pitch = DirectX::XMConvertToDegrees(std::asin(std::clamp(-direction.y / length, -1.0f, 1.0f)));
    // 角度と方向の往復誤差で、夜の境界に影が残らないようにする。
    constexpr float kAngleEpsilon = 1.0e-5f;
    if (pitch <= cycle.NightDegrees + kAngleEpsilon) return 0.0f;
    if (pitch >= cycle.StartDegrees - kAngleEpsilon) return 1.0f;
    const float t = (pitch - cycle.NightDegrees) / (cycle.StartDegrees - cycle.NightDegrees);
    return t * t * (3.0f - 2.0f * t);
}

DirectionalLightSettings LightingBlender::GetRenderLight(float night, float surfaceSaturation) const
{
    DirectionalLightSettings light = m_Current.Directional;
    if (night > 0.0f)
    {
        const MoonlightSettings& settings = m_Current.Moonlight;
        const float yaw = DirectX::XMConvertToRadians(settings.MoonYawDegrees);
        const float pitch = DirectX::XMConvertToRadians(settings.MoonPitchDegrees);
        const float horizontal = std::cos(pitch);
        light.MoonDirection = {horizontal * std::sin(yaw), -std::sin(pitch), horizontal * std::cos(yaw), night};
        const Vector3 moon = settings.MoonColor * settings.MoonIntensity;
        light.MoonColor = Vector4(moon.x, moon.y, moon.z, surfaceSaturation);
        const Vector3& shadow = settings.NightShadow;
        light.NightShadow = Vector4(shadow.x, shadow.y, shadow.z, 0.0f);
        const Vector3& ambient = settings.NightAmbient;
        light.Ambient = Color::Lerp(light.Ambient, Color(ambient.x, ambient.y, ambient.z, 1.0f), night);
    }
    return light;
}
