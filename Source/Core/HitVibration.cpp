#include "Core/HitVibration.h"

#include <algorithm>
#include <cmath>

namespace
{
    using Profile = HitVibrationSettings::Profile;

    // 振動しない命中では空の振動を返す。
    Profile SelectProfile(const HitVibrationSettings& settings, CharacterFaction victim, HitStrength strength, bool isKill)
    {
        const bool isEnemy = victim == CharacterFaction::Enemy;
        if (isEnemy && isKill) return settings.Kill;

        switch (strength)
        {
        case HitStrength::Light: return settings.Light;
        case HitStrength::Medium: return isEnemy ? settings.Medium : settings.PlayerHit;
        case HitStrength::Heavy: return isEnemy ? settings.Heavy : settings.PlayerHit;
        case HitStrength::None: break;
        }
        return {};
    }

    float GetPeak(const Profile& profile) { return std::max(profile.LowFrequency, profile.HighFrequency); }
}

void HitVibration::Request(CharacterFaction victim, HitStrength strength, bool isKill)
{
    const Profile profile = SelectProfile(Settings, victim, strength, isKill);
    if (profile.Seconds <= 0.0f || GetPeak(profile) < GetPeak(s_Current)) return;

    s_Current = profile;
}

void HitVibration::Tick(float realDeltaTime)
{
    if (s_Current.Seconds <= 0.0f || !std::isfinite(realDeltaTime) || realDeltaTime < 0.0f) return;

    s_Current.Seconds -= realDeltaTime;
    if (s_Current.Seconds <= 0.0f)
    {
        Clear();
    }
}
