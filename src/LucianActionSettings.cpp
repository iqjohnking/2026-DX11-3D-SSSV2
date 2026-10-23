#include "LucianActionSettings.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace
{
    bool NonNegative(float value) { return std::isfinite(value) && value >= 0.0f; }
    bool HasPhases(const LucianActionSettings& action, std::initializer_list<LucianPhase> names)
    {
        if (action.Phases.size() != names.size()) return false;
        std::size_t index = 0;
        for (LucianPhase name : names) if (action.Phases[index++].Name != name) return false;
        return true;
    }
}

bool LucianPlaybackSettings::IsValid() const
{
    return std::isfinite(PlaybackSpeed) && PlaybackSpeed > 0.0f &&
        std::isfinite(StartNormalizedTime) && std::isfinite(HoldNormalizedTime) &&
        StartNormalizedTime >= 0.0f && StartNormalizedTime < HoldNormalizedTime && HoldNormalizedTime <= 1.0f;
}

bool LucianActionPhaseSettings::IsValid() const
{
    const bool valid = Name >= LucianPhase::Main && Name <= LucianPhase::Charge &&
        End >= LucianPhaseEnd::Animation && End <= LucianPhaseEnd::Hold &&
        Animation < LucianAnimationState::Count && NonNegative(DurationSeconds) &&
        NonNegative(MoveCancelTailSeconds) && (DurationSeconds == 0.0f || MoveCancelTailSeconds <= DurationSeconds) &&
        NonNegative(ForwardDistance) && NonNegative(RiseHeight) && NonNegative(FallSpeed) &&
        (RiseHeight == 0.0f || DurationSeconds > 0.0f) &&
        NonNegative(MoveStartNormalizedTime) && std::isfinite(MoveEndNormalizedTime) &&
        MoveStartNormalizedTime < MoveEndNormalizedTime && MoveEndNormalizedTime <= 1.0f && Playback.IsValid();
    if (!valid) return false;
    // 効果の開始はイベントと同じ規則。固定長の段階は進度、不定長の段階は 0 の進度か秒数。
    const bool timed = End == LucianPhaseEnd::Animation || End == LucianPhaseEnd::Time;
    for (const LucianPhaseEffectSettings& effect : Effects)
    {
        if (effect.Effect.empty() || !NonNegative(effect.Progress) || effect.Progress > 1.0f ||
            !std::isfinite(effect.Offset.x) || !std::isfinite(effect.Offset.y) || !std::isfinite(effect.Offset.z)) return false;
        if (effect.Seconds)
        {
            if (timed || !std::isfinite(*effect.Seconds) || *effect.Seconds <= 0.0f || effect.Progress != 0.0f) return false;
        }
        else if (effect.Progress != 0.0f && (!timed || (End == LucianPhaseEnd::Time && DurationSeconds == 0.0f))) return false;
    }
    return true;
}

bool LucianActionEventDefinition::IsValid(const std::vector<LucianActionPhaseSettings>& phases) const
{
    if (!NonNegative(Progress) || Progress > 1.0f || Name.empty()) return false;
    // 秒数指定は段階を指定した不定長の段階だけ。固定長の段階は進度で指定する。
    if (Seconds)
    {
        if (!Phase || !std::isfinite(*Seconds) || *Seconds <= 0.0f || Progress != 0.0f) return false;
        for (const LucianActionPhaseSettings& phase : phases)
            if (phase.Name == *Phase)
                return phase.End != LucianPhaseEnd::Animation && phase.End != LucianPhaseEnd::Time;
        return false;
    }
    bool found = false;
    for (const LucianActionPhaseSettings& phase : phases)
    {
        if (Phase && phase.Name != *Phase) continue;
        found = true;
        if (phase.End != LucianPhaseEnd::Animation && phase.End != LucianPhaseEnd::Time)
        {
            if (!Phase || Progress != 0.0f) return false;
        }
        if (phase.End == LucianPhaseEnd::Time && phase.DurationSeconds == 0.0f && Progress != 0.0f) return false;
    }
    return found;
}

bool LucianActionCancelWindowSettings::IsValid(const std::vector<LucianActionPhaseSettings>& phases) const
{
    if (Targets.empty() || !NonNegative(StartProgress) || !std::isfinite(EndProgress) ||
        StartProgress > EndProgress || EndProgress > 1.0f) return false;
    for (std::size_t i = 0; i < Targets.size(); ++i)
    {
        const LucianActionState target = Targets[i];
        if (target != LucianActionState::DashForward && target != LucianActionState::DashBackward &&
            target != LucianActionState::JumpStart) return false;
        if (std::find(Targets.begin(), Targets.begin() + i, target) != Targets.begin() + i) return false;
    }
    bool found = false;
    for (const LucianActionPhaseSettings& phase : phases)
    {
        if (Phase && phase.Name != *Phase) continue;
        found = true;
        if (phase.End != LucianPhaseEnd::Animation && phase.End != LucianPhaseEnd::Time)
        {
            // 終了時刻が未定の段階は、段階全体の許可だけを指定できる。
            if (!Phase || StartProgress != 0.0f || EndProgress != 1.0f) return false;
        }
    }
    return found;
}

bool LucianActionSettingsSet::IsValid() const
{
    const LucianActionSettings* actions[] = {&Idle, &CombatIdle, &Walk, &Jog, &Run, &RunTurn180,
        &DashForward, &DashBackward, &AttackA, &AttackB, &AttackC, &JumpStart, &AirIdle, &Land,
        &DoubleJump, &HeavyAttack, &AirHeavyAttack};
    for (const LucianActionSettings* entry : actions)
    {
        const LucianActionSettings& a = *entry;
        if (!std::isfinite(a.AttackHitboxCenter.x) || !std::isfinite(a.AttackHitboxCenter.y) || !std::isfinite(a.AttackHitboxCenter.z) ||
            !NonNegative(a.AttackHitboxRadius) || a.AttackHitboxRadius == 0.0f || !a.Attack.IsValid() ||
            !NonNegative(a.StartSpeed) || !NonNegative(a.MaxSpeed) || a.StartSpeed > a.MaxSpeed ||
            !NonNegative(a.Acceleration) || !NonNegative(a.Deceleration) || !NonNegative(a.TurnDegreesPerSecond) ||
            !NonNegative(a.MinimumTurnSpeedScale) || a.MinimumTurnSpeedScale > 1.0f ||
            !NonNegative(a.AccelerationSeconds) || !NonNegative(a.DecelerationSeconds) ||
            !NonNegative(a.TimeoutSeconds) || !NonNegative(a.DirectionMemorySeconds) ||
            !std::isfinite(a.DirectionDot) || a.DirectionDot < -1.0f || a.DirectionDot > 1.0f ||
            !NonNegative(a.TurnSeconds) || !NonNegative(a.ComboInputLeadSeconds) || !NonNegative(a.ComboGate) || a.ComboGate > 1.0f ||
            !NonNegative(a.JumpVelocity) || !NonNegative(a.InputBufferSeconds)) return false;
        // 今ある動作だけを表現する。未実装の段階構成を読み込んで無視しない。
        if (entry == &AttackA || entry == &AttackB)
        {
            if (!HasPhases(a, {LucianPhase::Main, LucianPhase::Recovery})) return false;
        }
        else if (entry == &AirHeavyAttack)
        {
            if (!HasPhases(a, {LucianPhase::Rise, LucianPhase::Hover, LucianPhase::Fall, LucianPhase::Landing})) return false;
        }
        else if (entry == &HeavyAttack)
        {
            if (!HasPhases(a, {LucianPhase::Charge, LucianPhase::Main})) return false;
        }
        else if (!HasPhases(a, {LucianPhase::Main})) return false;
        for (const LucianActionPhaseSettings& phase : a.Phases)
            if (!phase.IsValid()) return false;
        for (const LucianActionEventDefinition& event : a.Events)
            if (!event.IsValid(a.Phases)) return false;
        for (const LucianActionCancelWindowSettings& window : a.CancelWindows)
            if (!window.IsValid(a.Phases)) return false;
        // 蓄力段階は Hold 段階を持つ動作だけ。押した秒数の昇順に並べる。
        float previousChargeSeconds = 0.0f;
        for (const LucianChargeLevelSettings& level : a.ChargeLevels)
        {
            if (!std::isfinite(level.MinSeconds) || level.MinSeconds <= previousChargeSeconds || !level.Attack.IsValid()) return false;
            previousChargeSeconds = level.MinSeconds;
        }
        const bool hasHoldPhase = std::any_of(a.Phases.begin(), a.Phases.end(),
            [](const LucianActionPhaseSettings& phase) { return phase.End == LucianPhaseEnd::Hold; });
        if (!a.ChargeLevels.empty() && !hasHoldPhase) return false;
        if ((entry == &DashForward || entry == &DashBackward) &&
            (a.Phases[0].DurationSeconds <= 0.0f || a.AccelerationSeconds + a.DecelerationSeconds > a.Phases[0].DurationSeconds)) return false;
    }
    using End = LucianPhaseEnd;
    // 現在の実装が扱う終了条件だけを許可する。入力継続や接地を時間終了として扱わない。
    for (const LucianActionSettings* action : {&Idle, &CombatIdle, &Walk, &Jog, &Run, &AirIdle})
        if (action->Phases[0].End != End::Input) return false;
    for (const LucianActionSettings* action : {&RunTurn180, &AttackA, &AttackB, &AttackC, &JumpStart, &DoubleJump, &Land})
        for (const LucianActionPhaseSettings& phase : action->Phases)
            if (phase.End != End::Animation) return false;
    if (DashForward.Phases[0].End != End::Time || DashBackward.Phases[0].End != End::Time ||
        AirHeavyAttack.Phases[0].End != End::Time || AirHeavyAttack.Phases[1].End != End::TimeAndHold ||
        AirHeavyAttack.Phases[2].End != End::Grounded || AirHeavyAttack.Phases[3].End != End::Time) return false;
    // 重攻撃は同じ素材の蓄力（放すまで停止位置で待つ）から揮刀へ続く。揮刀は停止位置から始める。
    const LucianActionPhaseSettings& charge = HeavyAttack.Phases[0];
    const LucianActionPhaseSettings& swing = HeavyAttack.Phases[1];
    if (charge.End != End::Hold || swing.End != End::Animation || charge.Animation != swing.Animation ||
        charge.Playback.HoldNormalizedTime >= 1.0f ||
        swing.Playback.StartNormalizedTime != charge.Playback.HoldNormalizedTime) return false;
    // 同じ素材を継続する空中攻撃では開始位置を飛ばさず、姿勢だけを保持する。
    for (const LucianActionPhaseSettings& phase : AirHeavyAttack.Phases)
        if (phase.Animation != LucianAnimationState::AirHeavyAttack) return false;
    return DoubleJump.JumpVelocity > 0.0f && AirHeavyAttack.Phases[2].FallSpeed > 0.0f;
}

bool LucianActionSettingsSet::IsCompatible(const LucianAnimationDefinitionSet& animations) const
{
    const LucianActionSettings* actions[] = {&Idle, &CombatIdle, &Walk, &Jog, &Run, &RunTurn180,
        &DashForward, &DashBackward, &AttackA, &AttackB, &AttackC, &JumpStart, &AirIdle, &Land,
        &DoubleJump, &HeavyAttack, &AirHeavyAttack};
    for (const LucianActionSettings* action : actions)
        for (const LucianActionPhaseSettings& phase : action->Phases)
        {
            const LucianAnimationDefinition* animation = animations.Find(phase.Animation);
            if (!animation || !animation->IsCompatible(phase.Playback)) return false;
        }
    return true;
}
