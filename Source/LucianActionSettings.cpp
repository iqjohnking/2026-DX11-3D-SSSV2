#include "LucianActionSettings.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <vector>
#include "MathUtil.h"

namespace
{
    bool IsPhaseSequencePresent(const LucianActionSettings& action, std::initializer_list<LucianPhase> names)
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

// 時間終了はゲーム時間、Animation 終了は再生範囲と速度から長さを求める。
float LucianActionPhaseSettings::GetDurationSeconds(float fullClipSeconds) const
{
    if (End != LucianPhaseEnd::Animation) return DurationSeconds;
    const float seconds = fullClipSeconds * (Playback.HoldNormalizedTime - Playback.StartNormalizedTime) / Playback.PlaybackSpeed;
    return (DurationSeconds > 0.0f) ? std::min(DurationSeconds, seconds) : seconds;
}

bool LucianActionPhaseSettings::IsValid() const
{
    const bool isValid = Name >= LucianPhase::Main && Name <= LucianPhase::Charge &&
        End >= LucianPhaseEnd::Animation && End <= LucianPhaseEnd::Hold &&
        Animation < LucianAnimationState::Count && MathUtil::IsNonNegative(DurationSeconds) &&
        MathUtil::IsNonNegative(MoveCancelTailSeconds) && (DurationSeconds == 0.0f || MoveCancelTailSeconds <= DurationSeconds) &&
        MathUtil::IsNonNegative(ForwardDistance) && MathUtil::IsNonNegative(RiseHeight) && MathUtil::IsNonNegative(FallSpeed) &&
        (RiseHeight == 0.0f || DurationSeconds > 0.0f) &&
        MathUtil::IsNonNegative(MoveStartNormalizedTime) && std::isfinite(MoveEndNormalizedTime) &&
        MoveStartNormalizedTime < MoveEndNormalizedTime && MoveEndNormalizedTime <= 1.0f && Playback.IsValid();
    if (!isValid) return false;
    return true;
}

bool LucianActionEventDefinition::IsValid(const std::vector<LucianActionPhaseSettings>& phases) const
{
    if (!MathUtil::IsNonNegative(Time) || TimeBasis < LucianEventTime::ActionRatio || TimeBasis > LucianEventTime::ClipRatio ||
        Repeat < LucianEventRepeat::Once || Repeat > LucianEventRepeat::EachLoop) return false;
    if (TimeBasis != LucianEventTime::PhaseSeconds && Time > 1.0f) return false;
    if (TimeBasis != LucianEventTime::ClipRatio && Repeat != LucianEventRepeat::Once) return false;
    if ((TimeBasis == LucianEventTime::ActionRatio) == Phase.has_value()) return false;
    const bool isEffect = Name.starts_with("Effect:") && Name.size() > 7;
    if (Name != "HitboxOn" && Name != "HitboxOff" && !isEffect && !(Name.starts_with("Sound:") && Name.size() > 6)) return false;
    if (!std::isfinite(Offset.x) || !std::isfinite(Offset.y) || !std::isfinite(Offset.z)) return false;
    if (!isEffect && Offset != DirectX::SimpleMath::Vector3::Zero) return false;
    bool isFound = false;
    for (const LucianActionPhaseSettings& phase : phases)
    {
        if (Phase && phase.Name != *Phase)
        {
            continue;
        }
        isFound = true;
        const bool isTimed = phase.End == LucianPhaseEnd::Animation || (phase.End == LucianPhaseEnd::Time && phase.DurationSeconds > 0.0f);
        if ((TimeBasis == LucianEventTime::ActionRatio || TimeBasis == LucianEventTime::PhaseRatio) && !isTimed) return false;
        if (TimeBasis == LucianEventTime::ClipRatio && (Time < phase.Playback.StartNormalizedTime || Time > phase.Playback.HoldNormalizedTime)) return false;
        if (TimeBasis == LucianEventTime::PhaseSeconds && phase.End == LucianPhaseEnd::Time && Time > phase.DurationSeconds) return false;
    }
    return isFound;
}

bool LucianActionCancelWindowSettings::IsValid(const std::vector<LucianActionPhaseSettings>& phases) const
{
    if (Targets.empty() || !MathUtil::IsNonNegative(StartProgress) || !std::isfinite(EndProgress) ||
        StartProgress > EndProgress || EndProgress > 1.0f) return false;
    for (std::size_t i = 0; i < Targets.size(); ++i)
    {
        const LucianActionState target = Targets[i];
        if (target != LucianActionState::DashForward && target != LucianActionState::DashBackward &&
            target != LucianActionState::JumpStart) return false;
        if (std::find(Targets.begin(), Targets.begin() + i, target) != Targets.begin() + i) return false;
    }
    bool isFound = false;
    for (const LucianActionPhaseSettings& phase : phases)
    {
        if (Phase && phase.Name != *Phase)
        {
            continue;
        }
        isFound = true;
        if (phase.End != LucianPhaseEnd::Animation && phase.End != LucianPhaseEnd::Time)
        {
            // 終了時刻が未定の段階は、段階全体の許可だけを指定できる。
            if (!Phase || StartProgress != 0.0f || EndProgress != 1.0f) return false;
        }
    }
    return isFound;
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
            !MathUtil::IsNonNegative(a.AttackHitboxRadius) || a.AttackHitboxRadius == 0.0f || !a.Attack.IsValid() ||
            !MathUtil::IsNonNegative(a.StartSpeed) || !MathUtil::IsNonNegative(a.MaxSpeed) || a.StartSpeed > a.MaxSpeed ||
            !MathUtil::IsNonNegative(a.Acceleration) || !MathUtil::IsNonNegative(a.Deceleration) || !MathUtil::IsNonNegative(a.TurnDegreesPerSecond) ||
            !MathUtil::IsNonNegative(a.MinimumTurnSpeedScale) || a.MinimumTurnSpeedScale > 1.0f ||
            !MathUtil::IsNonNegative(a.AccelerationSeconds) || !MathUtil::IsNonNegative(a.DecelerationSeconds) ||
            !MathUtil::IsNonNegative(a.TimeoutSeconds) || !MathUtil::IsNonNegative(a.DirectionMemorySeconds) ||
            !std::isfinite(a.DirectionDot) || a.DirectionDot < -1.0f || a.DirectionDot > 1.0f ||
            !MathUtil::IsNonNegative(a.TurnSeconds) || !MathUtil::IsNonNegative(a.ComboInputLeadSeconds) || !MathUtil::IsNonNegative(a.ComboGate) || a.ComboGate > 1.0f ||
            !MathUtil::IsNonNegative(a.JumpVelocity) || !MathUtil::IsNonNegative(a.InputBufferSeconds)) return false;
        // 今ある動作だけを表現する。未実装の段階構成を読み込んで無視しない。
        if (entry == &AttackA || entry == &AttackB)
        {
            if (!IsPhaseSequencePresent(a, {LucianPhase::Main, LucianPhase::Recovery})) return false;
        }
        else if (entry == &AirHeavyAttack)
        {
            if (!IsPhaseSequencePresent(a, {LucianPhase::Rise, LucianPhase::Hover, LucianPhase::Fall, LucianPhase::Landing})) return false;
        }
        else if (entry == &HeavyAttack)
        {
            if (!IsPhaseSequencePresent(a, {LucianPhase::Charge, LucianPhase::Main})) return false;
        }
        else if (!IsPhaseSequencePresent(a, {LucianPhase::Main})) return false;
        for (const LucianActionPhaseSettings& phase : a.Phases)
            if (!phase.IsValid()) return false;
        for (const LucianActionEventDefinition& event : a.Events)
            if (!event.IsValid(a.Phases)) return false;
        for (const LucianActionCancelWindowSettings& window : a.CancelWindows)
            if (!window.IsValid(a.Phases)) return false;
        // 溜め段階は Hold 段階を持つ動作だけ。押した秒数の昇順に並べる。
        float previousChargeSeconds = 0.0f;
        for (const LucianChargeLevelSettings& level : a.ChargeLevels)
        {
            if (!std::isfinite(level.MinSeconds) || level.MinSeconds <= previousChargeSeconds || !level.Attack.IsValid()) return false;
            previousChargeSeconds = level.MinSeconds;
        }
        const bool isHoldPhasePresent = std::any_of(a.Phases.begin(), a.Phases.end(),
            [](const LucianActionPhaseSettings& phase) { return phase.End == LucianPhaseEnd::Hold; });
        if (!a.ChargeLevels.empty() && !isHoldPhasePresent) return false;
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
    // 重攻撃は同じ素材の溜め（放すまで停止位置で待つ）から振りへ続く。振りは停止位置から始める。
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
            for (const LucianActionEventDefinition& event : action->Events)
                if (event.Phase == phase.Name && event.Repeat == LucianEventRepeat::EachLoop && !animation->IsLooping) return false;
        }
    return true;
}
