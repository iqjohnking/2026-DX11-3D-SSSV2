#include "Object/Character/Lucian/Action/LucianActionSettings.h"
#include "Object/Character/CharacterEvent.h"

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
        for (LucianPhase expectedPhase : expectedPhases)
        {
            if (actionSettings.Phases[index++].Phase != expectedPhase) return false;
        }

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
    if (DurationSeconds > 0.0f)
    {
        return std::min(DurationSeconds, seconds);
    }
    return seconds;
}

// TimeAndStop は始まった時点では全体の進度を持たないが、終わる時刻は決まる（時間と停止位置の遅い方）。
std::optional<float> LucianActionPhaseSettings::GetFixedEndSeconds(float fullClipSeconds) const
{
    if (IsTimed()) return GetDurationSeconds(fullClipSeconds);

    if (End != LucianPhaseEnd::TimeAndStop) return std::nullopt;

    return std::max(DurationSeconds, fullClipSeconds * (Playback.StopClipRatio - Playback.StartClipRatio) / Playback.PlaybackSpeed);
}

bool LucianActionPhaseSettings::IsSpinLeanDegreesValid() const
{
    return MathUtil::IsNonNegative(SpinLeanDegrees) && SpinLeanDegrees <= 90.0f;
}

bool LucianActionPhaseSettings::IsValid() const
{
    const bool isValid = Phase >= LucianPhase::Main && Phase <= LucianPhase::Charge &&
        End >= LucianPhaseEnd::Animation && End <= LucianPhaseEnd::SlowMotion &&
        Animation < LucianAnimationState::Count && MathUtil::IsNonNegative(DurationSeconds) &&
        MathUtil::IsNonNegative(ForwardDistance) && MathUtil::IsNonNegative(RiseHeight) && MathUtil::IsNonNegative(FallSpeed) &&
        IsSpinLeanDegreesValid() &&
        std::isfinite(SpinTurns) && (SpinTurns >= 0.0f || End == LucianPhaseEnd::SlowMotion) &&
        (SpinTurns == 0.0f || DurationSeconds > 0.0f || End == LucianPhaseEnd::SlowMotion) &&
        (RiseHeight == 0.0f || DurationSeconds > 0.0f) &&
        MathUtil::IsNonNegative(MoveStartClipRatio) && std::isfinite(MoveEndClipRatio) &&
        MoveStartClipRatio < MoveEndClipRatio && MoveEndClipRatio <= 1.0f && Playback.IsValid();
    if (!isValid) return false;

    return true;
}

namespace
{
    // 名前がそのまま種類になるイベント。新しい固定名はここへ一行足す。
    struct FixedEventName
    {
        std::string_view Name;
        LucianActionEventKind Kind;
    };
    constexpr FixedEventName kFixedEventNames[] =
    {
        {"HitboxOn", LucianActionEventKind::HitboxOn},
        {"HitboxOff", LucianActionEventKind::HitboxOff},
        {"Shockwave", LucianActionEventKind::Shockwave},
        {CharacterEvent::kShake, LucianActionEventKind::Shake},
        {"Afterimage", LucianActionEventKind::Afterimage},
        {"AirHop", LucianActionEventKind::AirHop},
    };

    // 前置きの後ろに素材名が続くイベント。新しい前置きはここへ一行足す。
    struct PrefixedEventName
    {
        std::string_view Prefix;
        LucianActionEventKind Kind;
    };
    constexpr PrefixedEventName kPrefixedEventNames[] =
    {
        {kLucianFootstepEventPrefix, LucianActionEventKind::Footstep},
        {kLucianExpressionEventPrefix, LucianActionEventKind::Expression},
    };
}

LucianActionEventKind GetLucianActionEventKind(std::string_view name)
{
    switch (CharacterEvent::GetKind(name))
    {
    case CharacterEvent::Kind::Sound: return LucianActionEventKind::Sound;
    case CharacterEvent::Kind::Particle: return LucianActionEventKind::Effect;
    case CharacterEvent::Kind::Shot: return LucianActionEventKind::Camera;
    default: break;
    }
    for (const FixedEventName& fixed : kFixedEventNames)
    {
        if (name == fixed.Name)
        {
            return fixed.Kind;
        }
    }
    for (const PrefixedEventName& prefixed : kPrefixedEventNames)
    {
        // 前置きだけで素材名が空のものは無効。
        if (name.starts_with(prefixed.Prefix) && name.size() > prefixed.Prefix.size())
        {
            return prefixed.Kind;
        }
    }
    return LucianActionEventKind::Invalid;
}

std::string_view GetLucianActionEventFixedName(LucianActionEventKind kind)
{
    for (const FixedEventName& fixed : kFixedEventNames)
    {
        if (fixed.Kind == kind)
        {
            return fixed.Name;
        }
    }
    return {};
}

std::string_view GetLucianActionEventResourceName(std::string_view name)
{
    if (GetLucianActionEventKind(name) == LucianActionEventKind::Invalid) return {};
    return CharacterEvent::Resource(name);
}

bool LucianActionEventDefinition::IsValid(const std::vector<LucianActionPhaseSettings>& phases) const
{
    if (!MathUtil::IsNonNegative(Time) || TimeBasis < LucianEventTime::ActionRatio || TimeBasis > LucianEventTime::ClipRatio ||
        Repeat < LucianEventRepeat::Once || Repeat > LucianEventRepeat::EachLoop) return false;
    if (TimeBasis != LucianEventTime::PhaseSeconds && Time > 1.0f) return false;

    if (TimeBasis != LucianEventTime::ClipRatio && Repeat != LucianEventRepeat::Once) return false;

    if ((TimeBasis == LucianEventTime::ActionRatio) == Phase.has_value()) return false;

    const LucianActionEventKind kind = GetLucianActionEventKind(Name);
    if (kind == LucianActionEventKind::Invalid) return false;
    if (kind != LucianActionEventKind::Footstep && !FootstepDust.empty()) return false;
    if (kind != LucianActionEventKind::Sound && Playback != SoundPlayback::Default) return false;
    if (Playback == SoundPlayback::UntilAnimationEnd) return false;

    if (!std::isfinite(Offset.x) || !std::isfinite(Offset.y) || !std::isfinite(Offset.z)) return false;

    if (kind != LucianActionEventKind::Effect && Offset != DirectX::SimpleMath::Vector3::Zero) return false;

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
        Input == LucianTransitionInput::JumpPressed || Input == LucianTransitionInput::DashPressed ||
        Input == LucianTransitionInput::PodProgramPressed;
    const bool isHeld = Input == LucianTransitionInput::LightAttackHeld || Input == LucianTransitionInput::HeavyAttackHeld ||
        Input == LucianTransitionInput::JumpHeld || Input == LucianTransitionInput::GuardHeld;
    // 先行入力は押した瞬間の入力だけ、押下秒数は押し続けの入力だけが意味を持つ。
    if (BufferSeconds > 0.0f && !isPressed) return false;

    if (HoldSeconds > 0.0f && !isHeld) return false;

    // 通常状態の規則はActionの時計を持たないため、時間の範囲を書かない。
    if (phases)
    {
        return Window.IsValid(*phases);
    }
    return Window.IsWholeAction();
}

namespace
{
    // 設定を使う状態が排他Actionか。接続規則を持てるのは排他Actionの設定だけ。
    bool IsExclusiveActionSettings(const LucianActionSettingsSet& actionSettingsSet, const LucianActionSettings& actionSettings)
    {
        for (const LucianActionTable::ActionStateEntry& row : LucianActionTable::kActionStates)
        {
            if (row.Settings && &(actionSettingsSet.*row.Settings) == &actionSettings && row.IsExclusive)
            {
                return true;
            }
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
        const LucianActionSettings& settings = this->*row.Settings;
        if (&settings == &AirJustEvadeAttack && settings.Phases.empty()) continue;
        allActionSettings.push_back(std::cref(settings));
    }
    return allActionSettings;
}

#if defined(_DEBUG)
void LucianActionSettingsSet::VisitEffectNames(const std::function<void(std::string& effectName)>& visit)
{
    for (const LucianActionTable::ActionSettingsEntry& row : LucianActionTable::kActionSettings)
    {
        LucianActionSettings& settings = this->*row.Settings;
        for (LucianActionEventDefinition& event : settings.Events)
        {
            CharacterEvent::VisitEffectName(event.Name, visit);
            visit(event.FootstepDust);
        }
        for (LucianChargeLevelSettings& level : settings.ChargeLevels)
        {
            visit(level.RushEffect);
        }
    }
    visit(DroneBeamShot.HitEffect);
    visit(GuardHit.HitEffect);
    visit(GuardHit.ParryEffect);
}
#endif

const LucianActionSettings* LucianActionSettingsSet::Find(LucianActionState actionState) const
{
    if (static_cast<std::size_t>(actionState) >= std::size(LucianActionTable::kActionStates)) return nullptr;

    const LucianActionTable::SettingsMember member = LucianActionTable::GetActionStateEntry(actionState).Settings;
    if (member)
    {
        return &(this->*member);
    }
    return nullptr;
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
        {
            if (phase.Animation == animationState)
            {
                return &phase;
            }
        }
    }
    return nullptr;
}

// 全 Action 設定が、実装の前提を満たしているかを検査する。
// 一つでも満たさないものがあれば false を返し、読み込みや編集の適用を拒否する。
bool LucianActionSettingsSet::IsValid() const
{
    // ===== Action ごとの検査 =====
    for (const LucianActionSettings& actionSettings : GetAllActionSettings())
    {
        // 数値の範囲：攻撃判定・速度・旋回・時間などが負でなく、上限と下限の関係が正しいか。
        if (!MathUtil::IsNonNegative(actionSettings.AttackHitboxRadius) || actionSettings.AttackHitboxRadius == 0.0f || !actionSettings.Attack.IsValid() ||
            // 速度は開始速度が最高速度を超えない。
            !MathUtil::IsNonNegative(actionSettings.StartSpeed) || !MathUtil::IsNonNegative(actionSettings.MaxSpeed) || actionSettings.StartSpeed > actionSettings.MaxSpeed ||
            // 加減速と旋回。
            !MathUtil::IsNonNegative(actionSettings.Acceleration) || !MathUtil::IsNonNegative(actionSettings.Deceleration) || !MathUtil::IsNonNegative(actionSettings.TurnDegreesPerSecond) ||
            !MathUtil::IsNonNegative(actionSettings.MinimumTurnSpeedScale) || actionSettings.MinimumTurnSpeedScale > 1.0f ||
            !MathUtil::IsNonNegative(actionSettings.AccelerationSeconds) || !MathUtil::IsNonNegative(actionSettings.DecelerationSeconds) ||
            // 時間と向きの条件（内積は -1 から 1）。
            !MathUtil::IsNonNegative(actionSettings.TimeoutSeconds) || !MathUtil::IsNonNegative(actionSettings.DirectionMemorySeconds) ||
            !MathUtil::IsNonNegative(actionSettings.RootMotionDelaySeconds) ||
            !std::isfinite(actionSettings.DirectionDot) || actionSettings.DirectionDot < -1.0f || actionSettings.DirectionDot > 1.0f ||
            // 旋回時間、ジャンプ。
            !MathUtil::IsNonNegative(actionSettings.TurnSeconds) || !MathUtil::IsNonNegative(actionSettings.JumpVelocity) ||
            !MathUtil::IsNonNegative(actionSettings.JumpGraceSeconds)) return false;

        // Phase の構成：今あるActionだけを表現する。未実装のPhase構成を読み込んで無視しない。
        // 反撃は姿を消して斬る Main だけ。終われば通常の空中へ戻る。
        if (&actionSettings == &AttackA || &actionSettings == &AttackB)
        {
            if (!HasExactPhaseSequence(actionSettings, {LucianPhase::Main, LucianPhase::Recovery})) return false;
        }
        else if (&actionSettings == &AirHeavyAttack)
        {
            if (!HasExactPhaseSequence(actionSettings, {LucianPhase::Rise, LucianPhase::Hover, LucianPhase::Fall, LucianPhase::Landing})) return false;
        }
        else if (&actionSettings == &HeavyAttack || &actionSettings == &LaunchAttack || &actionSettings == &Guard || &actionSettings == &ParryCounter)
        {
            if (!HasExactPhaseSequence(actionSettings, {LucianPhase::Charge, LucianPhase::Main})) return false;
        }
        else if (&actionSettings == &DroneBeam || &actionSettings == &AirDroneBeam)
        {
            if (!HasExactPhaseSequence(actionSettings, {LucianPhase::Charge, LucianPhase::Main, LucianPhase::Recovery})) return false;
        }
        else if (!HasExactPhaseSequence(actionSettings, {LucianPhase::Main})) return false;

        // 各 Phase の中身。SlowMotion 終了は精密回避と精密防御だけが使える。
        for (const LucianActionPhaseSettings& phase : actionSettings.Phases)
        {
            if (!phase.IsValid() || (phase.End == LucianPhaseEnd::SlowMotion && &actionSettings != &JustEvade && &actionSettings != &JustParry)) return false;
        }

        // 各イベントが、Action の Phase と矛盾しないか。
        for (const LucianActionEventDefinition& event : actionSettings.Events)
        {
            if (!event.IsValid(actionSettings.Phases)) return false;
        }

        // 接続規則：規則は排他Actionだけが持つ。通常状態のActionは FreeTransitions を使う。
        if (!actionSettings.Transitions.empty() && !IsExclusiveActionSettings(*this, actionSettings)) return false;

        for (const LucianTransitionRule& rule : actionSettings.Transitions)
        {
            if (!rule.IsValid(&actionSettings.Phases)) return false;
        }

        // 溜め段階：押した秒数の昇順に並べる。Hold Phase を持つActionだけが持てる。
        float previousChargeSeconds = 0.0f;
        for (const LucianChargeLevelSettings& level : actionSettings.ChargeLevels)
        {
            if (!std::isfinite(level.MinSeconds) || level.MinSeconds <= previousChargeSeconds || !level.Attack.IsValid()) return false;

            previousChargeSeconds = level.MinSeconds;
        }
        const bool isHoldPhasePresent = std::any_of(actionSettings.Phases.begin(), actionSettings.Phases.end(),
            [](const LucianActionPhaseSettings& phase) { return phase.End == LucianPhaseEnd::Hold; });
        if (!actionSettings.ChargeLevels.empty() && !isHoldPhasePresent) return false;

        // ダッシュ：Phase の長さがあり、加速と減速の合計がその長さに収まる。
        if ((&actionSettings == &DashForward || &actionSettings == &DashBackward || &actionSettings == &AirDashForward || &actionSettings == &AirDashBackward) &&
            (actionSettings.Phases[0].DurationSeconds <= 0.0f || actionSettings.AccelerationSeconds + actionSettings.DecelerationSeconds > actionSettings.Phases[0].DurationSeconds)) return false;
    }

    // ===== Phase の終了条件 =====
    using End = LucianPhaseEnd;

    // 現在の実装が扱う終了条件だけを許可する。入力継続や接地を時間終了として扱わない。
    // 通常状態：入力が続く間だけ続く。
    for (const LucianActionSettings* actionSettings : {&Idle, &CombatIdle, &Walk, &Jog, &Run, &AirIdle})
    {
        if (actionSettings->Phases[0].End != End::Input) return false;
    }

    // 素材の再生が終わったら終える Action。止まる演出は、停止位置で止めたまま少し待ってから終えてもよい（TimeAndHold）。
    for (const LucianActionSettings* actionSettings : {&RunTurn180, &AttackA, &AttackB, &AttackC, &SlamAttack, &JumpStart, &DoubleJump, &Land, &RunToStop})
    {
        for (const LucianActionPhaseSettings& phase : actionSettings->Phases)
        {
            const bool isStopHold = actionSettings == &RunToStop && phase.End == End::TimeAndStop;
            if (phase.End != End::Animation && !isStopHold) return false;
        }
    }

    // ダッシュと空中重攻撃：Phase ごとに決まった終了条件（時間・停止・接地）を使う。
    if (DashForward.Phases[0].End != End::Time || DashBackward.Phases[0].End != End::Time ||
        AirDashForward.Phases[0].End != End::Time || AirDashBackward.Phases[0].End != End::Time ||
        AirHeavyAttack.Phases[0].End != End::Time || AirHeavyAttack.Phases[1].End != End::TimeAndStop ||
        AirHeavyAttack.Phases[2].End != End::Grounded || AirHeavyAttack.Phases[3].End != End::Time) return false;

    // 空中攻撃と回転派生は一段だけで、時間で終わる。
    for (const LucianActionSettings* actionSettings : {&AirAttack, &AirAttackB, &AirAttackC, &SpinAttack})
    {
        if (actionSettings->Phases.size() != 1 || actionSettings->Phases[0].End != End::Time || actionSettings->Phases[0].DurationSeconds <= 0.0f) return false;
    }

    // 子機を掴むActionは跳躍を放すまで続く一段だけ。手に届いた後の下降速度が必要。
    if (DroneHold.Phases.size() != 1 || DroneHold.Phases[0].End != End::Input || DroneHold.Phases[0].FallSpeed <= 0.0f) return false;

    // ===== Action 固有の整合性 =====
    // 死亡：死亡の素材を、長さのある時間終了で再生する。
    const LucianActionPhaseSettings& death = Dead.Phases.front();
    if (death.Animation != LucianAnimationState::Dying || death.End != End::Time || death.DurationSeconds <= 0.0f) return false;

    // 重攻撃：同じ素材の溜め（放すまで停止位置で待つ）から振りへ続く。振りは停止位置から始める。
    const LucianActionPhaseSettings& charge = HeavyAttack.Phases[0];
    const LucianActionPhaseSettings& swing = HeavyAttack.Phases[1];
    if (charge.End != End::Hold || swing.End != End::Animation || charge.Animation != swing.Animation ||
        charge.Playback.StopClipRatio >= 1.0f ||
        swing.Playback.StartClipRatio != charge.Playback.StopClipRatio) return false;

    // 子機の光線：同じ素材で、引き絞り・放つ・構えを解くを続ける。途中で姿勢が飛ばないよう、再生範囲をつなげる。
    for (const LucianActionSettings* actionSettings : {&DroneBeam, &AirDroneBeam})
    {
        const LucianActionPhaseSettings& draw = actionSettings->Phases[0];
        const LucianActionPhaseSettings& release = actionSettings->Phases[1];
        const LucianActionPhaseSettings& lower = actionSettings->Phases[2];
        if (draw.End != End::Time || draw.DurationSeconds <= 0.0f || release.End != End::Time || lower.End != End::Animation ||
            draw.Animation != release.Animation || release.Animation != lower.Animation ||
            release.Playback.StartClipRatio != draw.Playback.StopClipRatio ||
            lower.Playback.StartClipRatio != release.Playback.StopClipRatio ||
            DroneBeamShot.Seconds > release.DurationSeconds) return false;
    }

    // 切り上げ：同じ素材の構えから振りへ続く。浮き上がる版は、上がり切るまでは終えない。
    const LucianActionPhaseSettings& windup = LaunchAttack.Phases[0];
    const LucianActionPhaseSettings& uppercut = LaunchAttack.Phases[1];
    const LucianActionPhaseSettings& launchRise = LaunchRiseAttack.Phases[0];
    if (windup.End != End::Time || windup.DurationSeconds <= 0.0f || uppercut.End != End::Animation ||
        windup.Animation != uppercut.Animation || uppercut.Playback.StartClipRatio != windup.Playback.StopClipRatio ||
        launchRise.End != End::Time || launchRise.DurationSeconds < Launch.RiseSeconds ||
        !MathUtil::IsNonNegative(Launch.RiseHeight) || Launch.RiseHeight <= 0.0f ||
        !MathUtil::IsNonNegative(Launch.RiseSeconds) || Launch.RiseSeconds <= 0.0f ||
        !MathUtil::IsNonNegative(Launch.EnemyHoldSeconds)) return false;

    // 空中重攻撃：同じ素材を継続するため、開始位置を飛ばさず、姿勢だけを保持する。
    for (const LucianActionPhaseSettings& phase : AirHeavyAttack.Phases)
    {
        if (phase.Animation != LucianAnimationState::AirHeavyAttack) return false;
    }

    // 通常状態の接続規則：Action の時計を持たない形式で検査する。
    for (const LucianTransitionRule& rule : FreeTransitions)
    {
        if (!rule.IsValid(nullptr)) return false;
    }

    // ジャスト回避：待機は素材の長さでは終えず、反撃は別素材を先頭から再生する。
    if (JustEvade.Phases[0].Animation != LucianAnimationState::JustEvade ||
        JustEvade.Phases[0].End != End::SlowMotion || JustEvade.Phases[0].DurationSeconds != 0.0f ||
        JustEvadeAttack.Phases[0].Animation != LucianAnimationState::JustEvadeAttack ||
        JustEvadeAttack.Phases[0].End != End::Time || JustEvadeAttack.Phases[0].DurationSeconds <= 0.0f) return false;

    const LucianJustEvadeAttackSettings& lift = JustEvadeAttackLift;
    const float counterSeconds = JustEvadeAttack.Phases[0].DurationSeconds;
    if (!MathUtil::IsNonNegative(lift.Radius) || lift.Radius <= 0.0f ||
        !MathUtil::IsNonNegative(lift.VerticalRange) || lift.VerticalRange <= 0.0f ||
        !MathUtil::IsNonNegative(lift.RiseHeight) || lift.RiseHeight <= 0.0f ||
        !MathUtil::IsNonNegative(lift.RiseSeconds) || lift.RiseSeconds <= 0.0f || lift.RiseSeconds > counterSeconds ||
        !MathUtil::IsNonNegative(lift.InvisibleSeconds) || lift.InvisibleSeconds <= 0.0f || lift.InvisibleSeconds > counterSeconds ||
        !MathUtil::IsNonNegative(lift.EnemyFallSeconds) || lift.EnemyFallSeconds < lift.RiseSeconds ||
        JustEvadeAttack.Attack.Strength != HitStrength::Light)
    {
        return false;
    }

    if (!AirJustEvadeAttack.Phases.empty())
    {
        const LucianActionPhaseSettings& phase = AirJustEvadeAttack.Phases.front();
        const LucianAirCounterPullSettings& pull = AirCounterPull;
        if (phase.Animation != LucianAnimationState::JustEvadeAttack || phase.End != End::Time ||
            !MathUtil::IsNonNegative(pull.Radius) || pull.Radius <= 0.0f ||
            !MathUtil::IsNonNegative(pull.StopDistance) || pull.StopDistance <= 0.0f || pull.StopDistance >= pull.Radius ||
            !MathUtil::IsNonNegative(pull.Distance) || pull.Distance <= 0.0f ||
            !MathUtil::IsNonNegative(pull.Seconds) || pull.Seconds <= 0.0f || pull.Seconds >= phase.DurationSeconds ||
            AirJustEvadeAttack.Attack.Strength != HitStrength::Light)
        {
            return false;
        }
        for (const LucianActionEventDefinition& event : AirJustEvadeAttack.Events)
        {
            if (GetLucianActionEventKind(event.Name) != LucianActionEventKind::HitboxOn) continue;
            if (event.TimeBasis != LucianEventTime::PhaseSeconds || event.Time < pull.Seconds || event.Time >= phase.DurationSeconds) return false;
        }
    }

    // 精密回避からの追撃：精密回避の姿勢のまま、決まった時間で敵の手前へ移る。
    if (JustEvadeWarp.Phases[0].Animation != LucianAnimationState::JustEvade ||
        JustEvadeWarp.Phases[0].End != End::Time || JustEvadeWarp.Phases[0].DurationSeconds <= 0.0f ||
        !MathUtil::IsNonNegative(JustEvadeWarpMove.MaxDistance) || JustEvadeWarpMove.MaxDistance <= 0.0f ||
        !MathUtil::IsNonNegative(JustEvadeWarpMove.StopDistance) || JustEvadeWarpMove.StopDistance <= 0.0f ||
        JustEvadeWarpMove.StopDistance >= JustEvadeWarpMove.MaxDistance) return false;

    // 防御：同じ素材を構え切る位置まで再生し、続きの沈み込みを経て、放すまで最後の姿勢を保つ。成功後の待機も同じ構えのまま、スローの長さで終える。
    const LucianActionPhaseSettings& guardRaise = Guard.Phases[0];
    const LucianActionPhaseSettings& guardKeep = Guard.Phases[1];
    if (guardRaise.End != End::Animation || guardKeep.End != End::Input ||
        guardRaise.Animation != LucianAnimationState::Guard || guardKeep.Animation != LucianAnimationState::Guard ||
        guardRaise.Playback.StopClipRatio >= 1.0f || guardKeep.Playback.StopClipRatio < guardRaise.Playback.StopClipRatio ||
        JustParry.Phases[0].Animation != LucianAnimationState::Guard || JustParry.Phases[0].End != End::SlowMotion ||
        JustParry.Phases[0].DurationSeconds != 0.0f ||
        !MathUtil::IsNonNegative(GuardHit.DamageRatio) || GuardHit.DamageRatio > 1.0f ||
        !MathUtil::IsNonNegative(JustParrySlowMotion.TimeScale) || JustParrySlowMotion.TimeScale <= 0.0f || JustParrySlowMotion.TimeScale > 1.0f ||
        !MathUtil::IsNonNegative(JustParrySlowMotion.Seconds) || JustParrySlowMotion.Seconds <= 0.0f ||
        !MathUtil::IsNonNegative(JustParrySlowMotion.ChainSeconds) || JustParrySlowMotion.ChainSeconds <= 0.0f ||
        !MathUtil::IsNonNegative(JustParrySlowMotion.TurnIntervalSeconds) || JustParrySlowMotion.TurnIntervalSeconds <= 0.0f) return false;

    // 精密防御からの反撃：同じ素材の構えのまま決まった時間で詰め、続きから斬る。
    const LucianActionPhaseSettings& counterDash = ParryCounter.Phases[0];
    const LucianActionPhaseSettings& counterSlash = ParryCounter.Phases[1];
    if (counterDash.End != End::Time || counterDash.DurationSeconds <= 0.0f || counterSlash.End != End::Animation ||
        counterDash.Animation != counterSlash.Animation || counterSlash.Playback.StartClipRatio != counterDash.Playback.StopClipRatio ||
        !MathUtil::IsNonNegative(ParryCounterDash.StopDistance) || ParryCounterDash.StopDistance <= 0.0f) return false;

    // 二段ジャンプの上昇速度と、空中重攻撃の落下速度が必要。
    return DoubleJump.JumpVelocity > 0.0f && AirHeavyAttack.Phases[2].FallSpeed > 0.0f;
}

bool LucianActionSettingsSet::IsCompatible(const LucianAnimationDefinitionSet& animationDefinitions) const
{
    for (const LucianActionSettings& actionSettings : GetAllActionSettings())
    {
        for (const LucianActionPhaseSettings& phase : actionSettings.Phases)
        {
            const LucianAnimationDefinition* animationDefinition = animationDefinitions.Find(phase.Animation);
            if (!animationDefinition || !animationDefinition->IsCompatible(phase.Playback)) return false;

            for (const LucianActionEventDefinition& event : actionSettings.Events)
            {
                if (event.Phase == phase.Phase && event.Repeat == LucianEventRepeat::EachLoop && !animationDefinition->IsLooping) return false;
            }
        }
    }
    return true;
}
