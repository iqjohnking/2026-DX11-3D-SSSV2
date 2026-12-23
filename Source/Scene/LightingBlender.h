#pragma once

#include "Scene/Stage/Area/AreaSettings.h"

/// 場面が描画に使う太陽光、月光と Toonを、指定された目標へ時間をかけて切り替える。
class LightingBlender final
{
public:
    /// 漸変せずに切り替える。
    void Reset(const AreaLightingSettings& lighting);
    /// 現在の値から target へ seconds 秒で移る。0 以下または有限でない時間を指定した場合は即時。
    void BlendTo(const AreaLightingSettings& target, float seconds);
    void Update(float deltaTime);
    const AreaLightingSettings& GetCurrent() const { return m_Current; }
    /// 直接書き換えた値は、漸変中なら次の Update で上書きされる。
    AreaLightingSettings& GetCurrent() { return m_Current; }
    static float GetDaylight(const DayNightSettings& cycle, const DirectX::SimpleMath::Vector4& direction);
    DirectionalLightSettings GetRenderLight(float night, float surfaceSaturation) const;
    static AreaLightingSettings Lerp(const AreaLightingSettings& from, const AreaLightingSettings& to, float t);

private:
    AreaLightingSettings m_From;
    AreaLightingSettings m_Target;
    AreaLightingSettings m_Current;
    float m_ElapsedSeconds = 0.0f;
    float m_DurationSeconds = 0.0f;
    bool m_IsBlending = false;
};
