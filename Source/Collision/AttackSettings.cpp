#include "Collision/AttackSettings.h"

#include <cmath>

#include "Math/MathUtil.h"

bool AttackSettings::IsValid() const
{
    return Damage > 0 && Type >= AttackType::Melee && Type <= AttackType::Ranged &&
        Strength >= HitStrength::None && Strength <= HitStrength::Heavy &&
        MathUtil::IsNonNegative(KnockbackSpeed) && MathUtil::IsNonNegative(LaunchSpeed) && MathUtil::IsNonNegative(KnockbackSeconds) &&
        MathUtil::IsNonNegative(ShakeDistance) && MathUtil::IsNonNegative(ShakeSeconds) && MathUtil::IsNonNegative(HitStopSeconds);
}
