#include "Core/JustEvadeFeedback.h"

#include <algorithm>
#include <cmath>

#include "Camera/Camera.h"

void JustEvadeFeedback::Request(const DirectX::SimpleMath::Vector3& worldPosition)
{
    s_Position = worldPosition;
    s_RippleElapsedSeconds = 0.0f;
}

void JustEvadeFeedback::Tick(float realDeltaTime, bool isSlowMotion)
{
    if (!std::isfinite(realDeltaTime) || realDeltaTime < 0.0f) return;

    const float duration = isSlowMotion ? Settings.BlurFadeSeconds : Settings.CounterBlurOutSeconds;
    const float step = duration > 0.0f ? realDeltaTime / duration : 1.0f;
    s_BlurAmount = std::clamp(s_BlurAmount + (isSlowMotion ? step : -step), 0.0f, 1.0f);
    if (s_RippleElapsedSeconds >= 0.0f)
    {
        s_RippleElapsedSeconds += realDeltaTime;
        if (s_RippleElapsedSeconds >= Settings.RippleSeconds)
        {
            s_RippleElapsedSeconds = -1.0f;
        }
    }
}

void JustEvadeFeedback::Clear()
{
    s_RippleElapsedSeconds = -1.0f;
    s_BlurAmount = 0.0f;
}

float JustEvadeFeedback::GetBlurStrength()
{
    // 入りも戻りも滑らかにする。
    return Settings.BlurStrength * s_BlurAmount * s_BlurAmount * (3.0f - 2.0f * s_BlurAmount);
}

RippleParameters JustEvadeFeedback::GetRipple(const Camera& camera, float width, float height)
{
    RippleParameters parameters;
    if (s_RippleElapsedSeconds < 0.0f || Settings.RippleSeconds <= 0.0f) return parameters;

    // 主役が画面の外なら中央から広げる。
    if (const auto screen = camera.ProjectToScreen(s_Position, width, height))
    {
        parameters.Center = {screen->x / width, screen->y / height};
    }
    const float t = s_RippleElapsedSeconds / Settings.RippleSeconds;
    // 速く広がって減速し、広がるほど弱まる。
    parameters.Radius = Settings.RippleRadius * (1.0f - (1.0f - t) * (1.0f - t));
    parameters.Width = Settings.RippleWidth;
    parameters.Strength = Settings.RippleStrength * (1.0f - t);
    return parameters;
}
