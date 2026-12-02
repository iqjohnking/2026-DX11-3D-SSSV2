#pragma once

#include "Scene/Stage/Area/AreaSettings.h"

// 場面が描画に使う光源・霧の現在値を持ち、目標へ指定秒数で近づける。どの光源を使うかは決めない。
class LightingBlender final
{
public:
    // 漸変せずに切り替える。
    void Reset(const AreaLightingSettings& lighting);
    // 現在の値から target へ seconds 秒で移る。0 以下は即時。
    void BlendTo(const AreaLightingSettings& target, float seconds);
    void Update(float deltaTime);
    const AreaLightingSettings& GetCurrent() const { return m_Current; }
    // 直接書き換えた値は、漸変中なら次の Update で上書きされる。
    AreaLightingSettings& GetCurrent() { return m_Current; }
    // 霧が片方にだけある場合は、無い側を濃さ 0 の同じ霧として補間する。
    static AreaLightingSettings Lerp(const AreaLightingSettings& from, const AreaLightingSettings& to, float t);

private:
    AreaLightingSettings m_From;
    AreaLightingSettings m_Target;
    AreaLightingSettings m_Current;
    float m_ElapsedSeconds = 0.0f;
    float m_DurationSeconds = 0.0f;
    bool m_IsBlending = false;
};
