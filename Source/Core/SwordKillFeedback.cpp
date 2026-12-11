#include "Core/SwordKillFeedback.h"

#include <cmath>
#include <memory>

#include "Camera/CameraManager.h"

void SwordKillFeedback::Request(const DirectX::SimpleMath::Vector3& swingDirection)
{
    s_ElapsedSeconds = 0.0f;
    if (const std::shared_ptr<CameraManager> cameras = CameraManager::GetInstance())
    {
        cameras->StartDirectionalShake(swingDirection, Settings.ShakeDegrees, Settings.ShakeSeconds, Settings.ShakeCycles);
    }
}

void SwordKillFeedback::Tick(float realDeltaTime)
{
    if (s_ElapsedSeconds < 0.0f || !std::isfinite(realDeltaTime) || realDeltaTime < 0.0f) return;

    s_ElapsedSeconds += realDeltaTime;
    if (s_ElapsedSeconds >= Settings.BlurSeconds)
    {
        Clear();
    }
}

float SwordKillFeedback::GetBlurStrength()
{
    if (s_ElapsedSeconds < 0.0f || Settings.BlurSeconds <= 0.0f) return 0.0f;

    // 斬った瞬間が最も強く、急に引いていく。
    const float remaining = 1.0f - s_ElapsedSeconds / Settings.BlurSeconds;
    return Settings.BlurStrength * remaining * remaining;
}
