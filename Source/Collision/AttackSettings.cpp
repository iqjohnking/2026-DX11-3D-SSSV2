#include "Collision/AttackSettings.h"

#include <cmath>

#include "Math/MathUtil.h"

bool AttackSettings::IsValid() const
{
    return Damage > 0 && Type >= AttackType::Melee && Type <= AttackType::Ranged &&
        Strength >= HitStrength::None && Strength <= HitStrength::Heavy &&
        MathUtil::IsNonNegative(KnockbackSpeed) && MathUtil::IsNonNegative(LaunchSpeed) && MathUtil::IsNonNegative(KnockbackSeconds) &&
        MathUtil::IsNonNegative(AirPopUpHeight) && MathUtil::IsNonNegative(AirPopUpSeconds) && (AirPopUpHeight == 0.0f || AirPopUpSeconds > 0.0f) &&
        MathUtil::IsNonNegative(AirSlamSpeed) && (AirSlamSpeed == 0.0f || KnockbackSeconds > 0.0f) &&
        MathUtil::IsNonNegative(ShakeDistance) && MathUtil::IsNonNegative(ShakeSeconds) && MathUtil::IsNonNegative(HitStopSeconds);
}
