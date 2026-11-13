#include "Object/Character/Lucian/Action/LucianActionSettings.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <vector>

#include "Math/MathUtil.h"

#include "Object/Character/Lucian/Action/LucianActionTable.h"

namespace
{
    bool HasExactPhaseSequence(const LucianActionSettings& actionSettings, std::initializer_list<LucianPhase> expectedPhases)
    {
        if (actionSettings.Phases.size() != expectedPhases.size()) return false;

        std::size_t index = 0;
        for (LucianPhase expectedPhase : expectedPhases) if (actionSettings.Phases[index++].Phase != expectedPhase) return false;

        return true;
    }
}

bool LucianPlaybackSettings::IsValid() const
{
    return std::isfinite(PlaybackSpeed) && PlaybackSpeed > 0.0f &&
        std::isfinite(StartClipRatio) && std::isfinite(StopClipRatio) &&
        StartClipRatio >= 0.0f && StartClipRatio < StopClipRatio && StopClipRatio <= 1.0f;
}

// 時間終了はゲーム時間、Animation 終了は再生範囲と速度から長さを求める。
float LucianActionPhaseSettings::GetDurationSeconds(float fullClipSeconds) const
{
    if (End != LucianPhaseEnd::Animation) return DurationSeconds;

    const float seconds = fullClipSeconds * (Playback.StopClipRatio - Playback.StartClipRatio) / Playback.PlaybackSpeed;
    return (DurationSeconds > 0.0f) ? std::min(DurationSeconds, seconds) : seconds;
}

bool LucianActionPhaseSettings::IsValid() const
{
    const bool isValid = Phase >= LucianPhase::Main && Phase <= LucianPhase::Charge &&
        End >= LucianPhaseEnd::Animation && End <= LucianPhaseEnd::SlowMotion &&
        Animation < LucianAnimationState::Count && MathUtil::IsNonNegative(DurationSeconds) &&
        MathUtil::IsNonNegative(MoveCancelTailSeconds) && (DurationSeconds == 0.0f || MoveCancelTailSeconds <= DurationSeconds) &&
        MathUtil::IsNonNegative(ForwardDistance) && MathUtil::IsNonNegative(RiseHeight) && MathUtil::IsNonNegative(FallSpeed) &&
        std::isfinite(SpinTurns) && (SpinTurns >= 0.0f || End == LucianPhaseEnd::SlowMotion) &&
        (SpinTurns == 0.0f || DurationSeconds > 0.0f || End == LucianPhaseEnd::SlowMotion) &&
        (RiseHeight == 0.0f || DurationSeconds > 0.0f) &&
        MathUtil::IsNonNegative(MoveStartClipRatio) && std::isfinite(MoveEndClipRatio) &&
        MoveStartClipRatio < MoveEndClipRatio && MoveEndClipRatio <= 1.0f && Playback.IsValid();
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
    if (Name != "HitboxOn" && Name != "HitboxOff" && Name != "JustEvadeAreaHit" && !isEffect && !(Name.starts_with("Sound:") && Name.size() > 6)) return false;

    if (!std::isfinite(Offset.x) || !std::isfinite(Offset.y) || !std::isfinite(Offset.z)) return false;

    if (!isEffect && Offset != DirectX::SimpleMath::Vector3::Zero) return false;

    bool isFound = false;
    for (const LucianActionPhaseSettings& phase : phases)
    {
        if (Phase && phase.Phase != *Phase)
        {
            continue;
        }
        isFound = true;
        // Time で長さ 0 のPhaseは、比率の基準になる長さがない。
        const bool isTimed = phase.IsTimed() && !(phase.End == LucianPhaseEnd::Time && phase.DurationSeconds <= 0.0f);
        if ((TimeBasis == LucianEventTime::ActionRatio || TimeBasis == LucianEventTime::PhaseRatio) && !isTimed) return false;

        if (TimeBasis == LucianEventTime::ClipRatio && (Time < phase.Playback.StartClipRatio || Time > phase.Playback.StopClipRatio)) return false;

        if (TimeBasis == LucianEventTime::PhaseSeconds && phase.End == LucianPhaseEnd::Time && Time > phase.DurationSeconds) return false;
    }
    return isFound;
}

bool LucianActionWindowSettings::IsValid(const std::vector<LucianActionPhaseSettings>& phases) const
{
    if (!MathUtil::IsNonNegative(StartRatio) || !std::isfinite(EndRatio) ||
        StartRatio > EndRatio || EndRatio > 1.0f) return false;
    bool isFound = false;
    for (const LucianActionPhaseSettings& phase : phases)
    {
        if (Phase && phase.Phase != *Phase)
        {
            continue;
        }
        isFound = true;
        if (!phase.IsTimed())
        {
            // 終了時刻が未定のPhaseは、Phase全体の許可だけを指定できる。
            if (!Phase || StartRatio != 0.0f || EndRatio != 1.0f) return false;
        }
    }
    return isFound;
}

bool LucianTransitionRule::IsValid(const std::vector<LucianActionPhaseSettings>* phases) const
{
    // 移り先は、総表で移り先にできるActionだけ（通常状態・未実装は不可）。
    if (Target >= LucianActionState::Count || !LucianActionTable::GetActionStateEntry(Target).IsTransitionTarget) return false;

    if (Input < LucianTransitionInput::LightAttackPressed || Input > LucianTransitionInput::Move) return false;

    if (!MathUtil::IsNonNegative(BufferSeconds) || !MathUtil::IsNonNegative(HoldSeconds)) return false;

    const bool isPressed = Input == LucianTransitionInput::LightAttackPressed || Input == LucianTransitionInput::HeavyAttackPressed ||
        Input == LucianTransitionInput::JumpPressed || Input == LucianTransitionInput::DashPressed;
    const bool isHeld = Input == LucianTransitionInput::LightAttackHeld || Input == LucianTransitionInput::JumpHeld;
    // 先行入力は押した瞬間の入力だけ、押下秒数は押し続けの入力だけが意味を持つ。
    if (BufferSeconds > 0.0f && !isPressed) return false;

    if (HoldSeconds > 0.0f && !isHeld) return false;

    // 通常状態の規則はActionの時計を持たないため、時間の範囲を書かない。
    return phases ? Window.IsValid(*phases) : Window.IsWholeAction();
}

namespace
{
    // 設定を使う状態が排他Actionか。接続規則を持てるのは排他Actionの設定だけ。
    bool IsExclusiveActionSettings(const LucianActionSettingsSet& actionSettingsSet, const LucianActionSettings& actionSettings)
    {
        for (const LucianActionTable::ActionStateEntry& row : LucianActionTable::kActionStates)
            if (row.Settings && &(actionSettingsSet.*row.Settings) == &actionSettings && row.IsExclusive)
            {
                return true;
            }
        return false;
    }
}

std::vector<std::reference_wrapper<const LucianActionSettings>> LucianActionSettingsSet::GetAllActionSettings() const
{
    std::vector<std::reference_wrapper<const LucianActionSettings>> allActionSettings;
    allActionSettings.reserve(std::size(LucianActionTable::kActionSettings));
    for (const LucianActionTable::ActionSettingsEntry& row : LucianActionTable::kActionSettings)
    {
        allActionSettings.push_back(std::cref(this->*row.Settings));
    }
    return allActionSettings;
}

const LucianActionSettings* LucianActionSettingsSet::Find(LucianActionState actionState) const
{
    if (static_cast<std::size_t>(actionState) >= std::size(LucianActionTable::kActionStates)) return nullptr;

    const LucianActionTable::SettingsMember member = LucianActionTable::GetActionStateEntry(actionState).Settings;
    return member ? &(this->*member) : nullptr;
}

const LucianActionPhaseSettings* LucianActionSettingsSet::FindAnimationPhase(LucianAnimationState animationState) const
{
    for (const LucianActionTable::ActionSettingsEntry& row : LucianActionTable::kActionSettings)
    {
        if (!row.IsAnimationPlaybackSource)
        {
            continue;
        }
        for (const LucianActionPhaseSettings& phase : (this->*row.Settings).Phases)
            if (phase.Animation == animationState)
            {
                return &phase;
            }
    }
    return nullptr;
}

bool LucianActionSettingsSet::IsValid() const
{
    for (const LucianActionSettings& actionSettings : GetAllActionSettings())
    {
        if (!MathUtil::IsNonNegative(actionSettings.AttackHitboxRadius) || actionSettings.AttackHitboxRadius == 0.0f || !actionSettings.Attack.IsValid() ||
            !MathUtil::IsNonNegative(actionSettings.StartSpeed) || !MathUtil::IsNonNegative(actionSettings.MaxSpeed) || actionSettings.StartSpeed > actionSettings.MaxSpeed ||
            !MathUtil::IsNonNegative(actionSettings.Acceleration) || !MathUtil::IsNonNegative(actionSettings.Deceleration) || !MathUtil::IsNonNegative(actionSettings.TurnDegreesPerSecond) ||
            !MathUtil::IsNonNegative(actionSettings.MinimumTurnSpeedScale) || actionSettings.MinimumTurnSpeedScale > 1.0f ||
            !MathUtil::IsNonNegative(actionSettings.AccelerationSeconds) || !MathUtil::IsNonNegative(actionSettings.DecelerationSeconds) ||
            !MathUtil::IsNonNegative(actionSettings.TimeoutSeconds) || !MathUtil::IsNonNegative(actionSettings.DirectionMemorySeconds) ||
            !std::isfinite(actionSettings.DirectionDot) || actionSettings.DirectionDot < -1.0f || actionSettings.DirectionDot > 1.0f ||
            !MathUtil::IsNonNegative(actionSettings.TurnSeconds) || !MathUtil::IsNonNegative(actionSettings.JumpVelocity) ||
            !MathUtil::IsNonNegative(actionSettings.HopDecay) || actionSettings.HopDecay > 1.0f) return false;
        // 今あるActionだけを表現する。未実装のPhase構成を読み込んで無視しない。
        if (&actionSettings == &AttackA || &actionSettings == &AttackB)
        {
            if (!HasExactPhaseSequence(actionSettings, {LucianPhase::Main, LucianPhase::Recovery})) return false;
        }
        else if (&actionSettings == &AirHeavyAttack)
        {
            if (!HasExactPhaseSequence(actionSettings, {LucianPhase::Rise, LucianPhase::Hover, LucianPhase::Fall, LucianPhase::Landing})) return false;
        }
        else if (&actionSettings == &HeavyAttack)
        {
            if (!HasExactPhaseSequence(actionSettings, {LucianPhase::Charge, LucianPhase::Main})) return false;
        }
        else if (!HasExactPhaseSequence(actionSettings, {LucianPhase::Main})) return false;

        for (const LucianActionPhaseSettings& phase : actionSettings.Phases)
            if (!phase.IsValid() || (phase.End == LucianPhaseEnd::SlowMotion && &actionSettings != &JustEvade)) return false;
        for (const LucianActionEventDefinition& event : actionSettings.Events)
            if (!event.IsValid(actionSettings.Phases)) return false;
        // 規則は排他Actionだけが持つ。通常状態のActionは FreeTransitions を使う。
        if (!actionSettings.Transitions.empty() && !IsExclusiveActionSettings(*this, actionSettings)) return false;

        for (const LucianTransitionRule& rule : actionSettings.Transitions)
            if (!rule.IsValid(&actionSettings.Phases)) return false;
        // 溜め段階は Hold Phaseを持つActionだけ。押した秒数の昇順に並べる。
        float previousChargeSeconds = 0.0f;
        for (const LucianChargeLevelSettings& level : actionSettings.ChargeLevels)
        {
            if (!std::isfinite(level.MinSeconds) || level.MinSeconds <= previousChargeSeconds || !level.Attack.IsValid()) return false;

            previousChargeSeconds = level.MinSeconds;
        }
        const bool isHoldPhasePresent = std::any_of(actionSettings.Phases.begin(), actionSettings.Phases.end(),
            [](const LucianActionPhaseSettings& phase) { return phase.End == LucianPhaseEnd::Hold; });
        if (!actionSettings.ChargeLevels.empty() && !isHoldPhasePresent) return false;

        if ((&actionSettings == &DashForward || &actionSettings == &DashBackward) &&
            (actionSettings.Phases[0].DurationSeconds <= 0.0f || actionSettings.AccelerationSeconds + actionSettings.DecelerationSeconds > actionSettings.Phases[0].DurationSeconds)) return false;
    }
    using End = LucianPhaseEnd;
    // 現在の実装が扱う終了条件だけを許可する。入力継続や接地を時間終了として扱わない。
    for (const LucianActionSettings* actionSettings : {&Idle, &CombatIdle, &Walk, &Jog, &Run, &AirIdle})
        if (actionSettings->Phases[0].End != End::Input) return false;
    for (const LucianActionSettings* actionSettings : {&RunTurn180, &AttackA, &AttackB, &AttackC, &JumpStart, &DoubleJump, &Land})
        for (const LucianActionPhaseSettings& phase : actionSettings->Phases)
            if (phase.End != End::Animation) return false;
    if (DashForward.Phases[0].End != End::Time || DashBackward.Phases[0].End != End::Time ||
        AirHeavyAttack.Phases[0].End != End::Time || AirHeavyAttack.Phases[1].End != End::TimeAndStop ||
        AirHeavyAttack.Phases[2].End != End::Grounded || AirHeavyAttack.Phases[3].End != End::Time) return false;
    // 空中攻撃と回転派生は一段だけで、時間で終わる。回転はPhaseの長さに配分するため、長さが必要。
    for (const LucianActionSettings* actionSettings : {&AirAttack, &SpinAttack})
        if (actionSettings->Phases.size() != 1 || actionSettings->Phases[0].End != End::Time || actionSettings->Phases[0].DurationSeconds <= 0.0f) return false;
    // 子機を掴むActionは跳躍を放すまで続く一段だけ。手に届いた後の下降速度が必要。
    if (PodHold.Phases.size() != 1 || PodHold.Phases[0].End != End::Input || PodHold.Phases[0].FallSpeed <= 0.0f) return false;

    const LucianActionPhaseSettings& death = Dead.Phases.front();
    if (death.Animation != LucianAnimationState::Dying || death.End != End::Time || death.DurationSeconds <= 0.0f) return false;

    // 重攻撃は同じ素材の溜め（放すまで停止位置で待つ）から振りへ続く。振りは停止位置から始める。
    const LucianActionPhaseSettings& charge = HeavyAttack.Phases[0];
    const LucianActionPhaseSettings& swing = HeavyAttack.Phases[1];
    if (charge.End != End::Hold || swing.End != End::Animation || charge.Animation != swing.Animation ||
        charge.Playback.StopClipRatio >= 1.0f ||
        swing.Playback.StartClipRatio != charge.Playback.StopClipRatio) return false;
    // 同じ素材を継続する空中攻撃では開始位置を飛ばさず、姿勢だけを保持する。
    for (const LucianActionPhaseSettings& phase : AirHeavyAttack.Phases)
        if (phase.Animation != LucianAnimationState::AirHeavyAttack) return false;
    for (const LucianTransitionRule& rule : FreeTransitions)
        if (!rule.IsValid(nullptr)) return false;
    // 待機は素材の長さでは終えず、反撃は別素材を先頭から再生する。
    if (JustEvade.Phases[0].Animation != LucianAnimationState::JustEvade ||
        JustEvade.Phases[0].End != End::SlowMotion || JustEvade.Phases[0].DurationSeconds != 0.0f ||
        JustEvadeAttack.Phases[0].Animation != LucianAnimationState::JustEvadeAttack ||
        JustEvadeAttack.Phases[0].End != End::Time || JustEvadeAttack.Phases[0].DurationSeconds <= 0.0f) return false;

    return DoubleJump.JumpVelocity > 0.0f && AirHeavyAttack.Phases[2].FallSpeed > 0.0f;
}

bool LucianActionSettingsSet::IsCompatible(const LucianAnimationDefinitionSet& animationDefinitions) const
{
    for (const LucianActionSettings& actionSettings : GetAllActionSettings())
        for (const LucianActionPhaseSettings& phase : actionSettings.Phases)
        {
            const LucianAnimationDefinition* animationDefinition = animationDefinitions.Find(phase.Animation);
            if (!animationDefinition || !animationDefinition->IsCompatible(phase.Playback)) return false;

            for (const LucianActionEventDefinition& event : actionSettings.Events)
                if (event.Phase == phase.Phase && event.Repeat == LucianEventRepeat::EachLoop && !animationDefinition->IsLooping) return false;
        }
    return true;
}
