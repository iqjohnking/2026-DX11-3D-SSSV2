#include "Object/Character/Lucian/Camera/LucianCameraOffsets.h"

#include <algorithm>
#include <cmath>

using namespace DirectX::SimpleMath;

// ===== 開始 =====

void LucianCameraOffsets::StartShot(const LucianCameraShotSettings& shot, bool isHeldThroughRun)
{
    // 別のフレームで始まった運鏡は置き換え、今の重みを新しい運鏡へ引き継ぐ。同じフレームの運鏡は並べて働かせる。
    if (m_ShotFrame != m_Frame || m_Shots.empty())
    {
        float carryWeight = 0.0f;
        for (const ActiveShot& active : m_Shots)
        {
            carryWeight = std::max(carryWeight, active.Weight);
        }
        m_Shots.clear();
        m_ShotCarryWeight = carryWeight;
        m_ShotFrame = m_Frame;
    }
    ActiveShot active;
    active.Settings = shot;
    active.IsHeldThroughRun = isHeldThroughRun;
    active.StartWeight = m_ShotCarryWeight;
    active.Weight = m_ShotCarryWeight;
    m_Shots.push_back(active);
}

// ===== 毎フレーム =====

void LucianCameraOffsets::UpdateShots(float deltaTime)
{
    ++m_Frame;
    for (ActiveShot& active : m_Shots)
    {
        const LucianCameraShotSettings& settings = active.Settings;
        active.Seconds += deltaTime;
        if (!active.IsReleased && !active.IsHeldThroughRun && !settings.IsHeldUntilActionEnd &&
            active.Seconds >= settings.BlendInSeconds + settings.HoldSeconds)
        {
            const float overflowSeconds = active.Seconds - (settings.BlendInSeconds + settings.HoldSeconds);
            active.IsReleased = true;
            active.StartWeight = 1.0f;
            active.Seconds = overflowSeconds;
        }
        const float blendSeconds = active.IsReleased ? settings.BlendOutSeconds : settings.BlendInSeconds;
        const float targetWeight = active.IsReleased ? 0.0f : 1.0f;
        float ratio = (blendSeconds > 0.0f) ? std::min(active.Seconds / blendSeconds, 1.0f) : 1.0f;
        ratio = ratio * ratio * (3.0f - 2.0f * ratio);
        active.Weight = active.StartWeight + (targetWeight - active.StartWeight) * ratio;
    }
    std::erase_if(m_Shots, [](const ActiveShot& active) { return active.IsReleased && active.Weight <= 0.0f; });
}

void LucianCameraOffsets::UpdateDronePivot(const Vector3& followOffset, float targetBlend, float followSpeed, float deltaTime)
{
    // 上を向く間は、主角の体に視界を塞がれないよう、カメラの支点を子機のほうへゆっくり寄せる。
    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    m_DroneBlend += (targetBlend - m_DroneBlend) * (1.0f - std::exp(-followSpeed * safeDeltaTime));
    m_PivotOffset = followOffset * m_DroneBlend;
}

// ===== 終了 =====

void LucianCameraOffsets::ReleaseShots(ShotRelease release)
{
    for (ActiveShot& active : m_Shots)
    {
        if (active.IsReleased) continue;
        if (release == ShotRelease::ExceptRun && active.IsHeldThroughRun) continue;
        if (release == ShotRelease::RunOnly && !active.IsHeldThroughRun) continue;

        active.IsReleased = true;
        active.Seconds = 0.0f;
        active.StartWeight = active.Weight;
    }
}

// ===== 細部 =====

CameraShotOffset LucianCameraOffsets::GetShotOffset() const
{
    CameraShotOffset total{};
    for (const ActiveShot& active : m_Shots)
    {
        const CameraShotOffset& offset = active.Settings.Offset;
        const float weight = active.Weight;
        total.Position += offset.Position * weight;
        total.LookAt += offset.LookAt * weight;
        total.ArmLength += offset.ArmLength * weight;
        total.FieldOfViewDegrees += offset.FieldOfViewDegrees * weight;
        total.YawDegrees += offset.YawDegrees * weight;
        total.PitchDegrees += offset.PitchDegrees * weight;
    }
    return total;
}
