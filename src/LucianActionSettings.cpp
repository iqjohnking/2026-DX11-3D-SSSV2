#include "LucianActionSettings.h"

#include <cmath>

bool LucianActionSettingsSet::IsValid() const
{
    const LucianActionSettingsSet& actions = *this;
    const auto isValidValue = [](float value) { return std::isfinite(value) && value >= 0.0f; };
    if (!std::isfinite(actions.DoubleJump.JumpVelocity) || actions.DoubleJump.JumpVelocity <= 0.0f) return false;
    const LucianAirHeavyAttackSettings& airHeavy = actions.AirHeavyAttack;
    if (!isValidValue(airHeavy.RiseHeight) || !isValidValue(airHeavy.RiseSeconds) ||
        (airHeavy.RiseHeight > 0.0f && airHeavy.RiseSeconds <= 0.0f) || !isValidValue(airHeavy.HoverSeconds) ||
        !isValidValue(airHeavy.FallSpeed) || airHeavy.FallSpeed <= 0.0f ||
        !isValidValue(airHeavy.LandingHoldSeconds)) return false;
    const LucianActionSettings* settings[] =
    {
        &actions.Idle, &actions.CombatIdle, &actions.Walk, &actions.Jog, &actions.Run,
        &actions.RunTurn180, &actions.DashForward, &actions.DashBackward,
        &actions.AttackA, &actions.AttackARecovery, &actions.AttackB, &actions.AttackBRecovery,
        &actions.AttackC, &actions.JumpStart, &actions.AirIdle, &actions.Land, &actions.DoubleJump,
        &actions.HeavyAttack, &actions.AirHeavyAttack.Combat,
    };
    for (const LucianActionSettings* entry : settings)
    {
        const LucianActionSettings& action = *entry;
        if (!std::isfinite(action.AttackHitboxCenter.x) || !std::isfinite(action.AttackHitboxCenter.y) ||
            !std::isfinite(action.AttackHitboxCenter.z) || !isValidValue(action.AttackHitboxRadius) ||
            action.AttackHitboxRadius <= 0.0f || !action.Attack.IsValid() || !isValidValue(action.StartSpeed) ||
            !isValidValue(action.MaxSpeed) || action.StartSpeed > action.MaxSpeed ||
            !isValidValue(action.Acceleration) || !isValidValue(action.Deceleration) ||
            !isValidValue(action.TurnDegreesPerSecond) || !isValidValue(action.MinimumTurnSpeedScale) ||
            action.MinimumTurnSpeedScale > 1.0f || !isValidValue(action.DurationSeconds) ||
            !isValidValue(action.AccelerationSeconds) || !isValidValue(action.DecelerationSeconds) ||
            !isValidValue(action.ForwardDistance) || !std::isfinite(action.MoveStartNormalizedTime) ||
            !std::isfinite(action.MoveEndNormalizedTime) || action.MoveStartNormalizedTime < 0.0f ||
            action.MoveStartNormalizedTime >= action.MoveEndNormalizedTime || action.MoveEndNormalizedTime > 1.0f ||
            !isValidValue(action.TimeoutSeconds) || !isValidValue(action.DirectionMemorySeconds) ||
            !std::isfinite(action.DirectionDot) || action.DirectionDot < -1.0f || action.DirectionDot > 1.0f ||
            !isValidValue(action.TurnSeconds) || !isValidValue(action.ComboInputLeadSeconds) ||
            !std::isfinite(action.ComboGate) || action.ComboGate < 0.0f || action.ComboGate > 1.0f ||
            !isValidValue(action.MoveCancelTailSeconds) ||
            action.MoveCancelTailSeconds > action.DurationSeconds || !isValidValue(action.JumpVelocity) || !isValidValue(action.InputBufferSeconds))
            return false;
        if ((entry == &actions.DashForward || entry == &actions.DashBackward) &&
            (action.DurationSeconds <= 0.0f || action.AccelerationSeconds + action.DecelerationSeconds > action.DurationSeconds))
            return false;
    }
    return true;
}
