#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>
#include <SimpleMath.h>
#include "Collider.h"
#include "LucianAnimationDefinition.h"

enum class LucianActionState
{
    Locomotion, CombatIdle, RunTurn180, DashForward, DashBackward,
    AttackA, AttackB, AttackC,
    HeavyAttack, AirHeavyAttack, JumpStart, Airborne, Landing, DoubleJump,
    PodGrab, PodHold, PodRelease, SelfDestruct, Dead,
};

// 段階の終了条件。Input／Grounded／TimeAndHold／Hold は全体の長さが未確定なので、動作全体の進度を持たない。
// Hold は動作を始めた入力を放し、素材が停止位置に達したら終える。
enum class LucianPhaseEnd { Animation, Time, Grounded, Input, TimeAndHold, Hold };
enum class LucianPhase { Main, Recovery, Rise, Hover, Fall, Landing, Charge };

// 段階が始める粒子効果。開始は段階内の進度（固定長の段階）か秒数（不定長の段階）で指定する。
// 効果自身は単発か循環かだけを持ち、循環効果はこの段階が終わると動作側が止める。
struct LucianPhaseEffectSettings
{
    // assets/settings/particles.json の effects の名前。
    std::string Effect;
    float Progress = 0.0f;
    // 不定長の段階だけで使う、段階開始からの実時間。指定時は Progress を使わない。
    std::optional<float> Seconds;
    // Lucian の局所座標での発射位置。前方は -Z。
    DirectX::SimpleMath::Vector3 Offset{};
};

struct LucianActionPhaseSettings
{
    bool IsValid() const;
    LucianPhase Name = LucianPhase::Main;
    LucianAnimationState Animation = LucianAnimationState::Count;
    LucianPhaseEnd End = LucianPhaseEnd::Input;
    // 実時間の秒数。Time などは段階の長さ、Animation では 0 が素材の再生範囲全体で、正の値はその上限。
    float DurationSeconds = 0.0f;
    float MoveCancelTailSeconds = 0.0f;
    bool AllowLedgeFall = false;
    float ForwardDistance = 0.0f;
    float MoveStartNormalizedTime = 0.0f;
    float MoveEndNormalizedTime = 1.0f;
    float RiseHeight = 0.0f;
    float FallSpeed = 0.0f;
    LucianPlaybackSettings Playback;
    std::vector<LucianPhaseEffectSettings> Effects;
};

// 時刻は動作の進度。Phase 指定時はその段階の進度で、素材の再生位置は参照しない。
// 不定長の段階は進度を計算できないため、開始時の Progress = 0 か、段階開始からの Seconds で指定する。
struct LucianActionEventDefinition
{
    bool IsValid(const std::vector<LucianActionPhaseSettings>& phases) const;
    float Progress = 0.0f;
    // 不定長の段階だけで使う、段階開始からの実時間。指定時は Progress を使わない。
    std::optional<float> Seconds;
    std::string Name;
    std::optional<LucianPhase> Phase;
};

// 取消先は前方・後方回避と接地ジャンプ。動作の CancelWindows が空なら取消不可。
// Phase がなければ動作全体の進度、指定時はその段階の進度を使う。
struct LucianActionCancelWindowSettings
{
    bool IsValid(const std::vector<LucianActionPhaseSettings>& phases) const;
    std::vector<LucianActionState> Targets;
    std::optional<LucianPhase> Phase;
    float StartProgress = 0.0f;
    float EndProgress = 1.0f;
};

// Hold 段階を放したときの攻撃。MinSeconds 以上押し続けた最後の段階を使い、どれにも届かなければ動作の Attack を使う。
struct LucianChargeLevelSettings
{
    float MinSeconds = 0.0f;
    AttackSettings Attack;
};

// 一動作の完全な設定。調整値は assets/settings/lucian.json の actionDefaults と各動作の差分に置く。
// 速度・距離はワールド単位、時間は秒、NormalizedTime と ComboGate は再生率 0～1。
struct LucianActionSettings
{
    // Actor の局所座標の攻撃判定。前進窓とは独立。
    DirectX::SimpleMath::Vector3 AttackHitboxCenter{};
    float AttackHitboxRadius = 0.0f;
    AttackSettings Attack; // ダメージ・方向規則・被弾反応。判定の有効期間とは独立。

    float StartSpeed = 0.0f;
    float MaxSpeed = 0.0f;
    float Acceleration = 0.0f;
    float Deceleration = 0.0f;
    float TurnDegreesPerSecond = 0.0f;
    // 曲線旋回時の最低速度比。
    float MinimumTurnSpeedScale = 0.0f;
    float AccelerationSeconds = 0.0f;
    float DecelerationSeconds = 0.0f;

    float TimeoutSeconds = 0.0f;
    float DirectionMemorySeconds = 0.0f;
    float DirectionDot = 0.0f;
    float TurnSeconds = 0.0f;
    float ComboInputLeadSeconds = 0.0f;
    float ComboGate = 1.0f;
    // JumpStart は接地ジャンプ、DoubleJump は空中ジャンプの初速。他の動作では使わない。
    float JumpVelocity = 0.0f;
    // 秒数で失効する先行入力。0 は無効。攻撃は ComboInputLeadSeconds を使う。
    float InputBufferSeconds = 0.0f;
    // Phase のないイベントと ComboGate は、固定長の全段階を合計した 0～1。
    std::vector<LucianActionEventDefinition> Events;
    std::vector<LucianActionPhaseSettings> Phases;
    // 受付・先行入力・操作提示は同じ取消窓を参照する。
    std::vector<LucianActionCancelWindowSettings> CancelWindows;
    // Hold 段階を持つ動作だけが使う。MinSeconds の昇順。
    std::vector<LucianChargeLevelSettings> ChargeLevels;
    const LucianActionPhaseSettings* FindPhase(LucianPhase name) const
    {
        for (const LucianActionPhaseSettings& phase : Phases) if (phase.Name == name) return &phase;
        return nullptr;
    }
};

// 各動作の完全な設定を保持する集合。値は LucianDataLoader がデータファイルから作る。
struct LucianActionSettingsSet
{
    // 全動作の範囲と相互条件を確認する。
    bool IsValid() const;
    bool IsCompatible(const LucianAnimationDefinitionSet& animations) const;

    LucianActionSettings Idle;
    LucianActionSettings CombatIdle;
    LucianActionSettings Walk;
    LucianActionSettings Jog;
    LucianActionSettings Run;
    LucianActionSettings RunTurn180;
    LucianActionSettings DashForward;
    LucianActionSettings DashBackward;
    LucianActionSettings AttackA;
    LucianActionSettings AttackB;
    LucianActionSettings AttackC;
    LucianActionSettings JumpStart;
    LucianActionSettings AirIdle;
    LucianActionSettings Land;
    // 二段ジャンプも独立した段階設定を持ち、JumpStart の素材を再利用する。
    LucianActionSettings DoubleJump;
    LucianActionSettings AirHeavyAttack;
    LucianActionSettings HeavyAttack;

    // 全動作を順に調べる用途（資源の事前読み込みなど）に使う。
    std::array<const LucianActionSettings*, 17> GetAllActions() const
    {
        return {&Idle, &CombatIdle, &Walk, &Jog, &Run, &RunTurn180, &DashForward, &DashBackward, &AttackA, &AttackB,
            &AttackC, &JumpStart, &AirIdle, &Land, &DoubleJump, &AirHeavyAttack, &HeavyAttack};
    }

    // 汎用設定を持たない状態は nullptr。呼び出し側で確認する。
    const LucianActionSettings* Find(LucianActionState state) const
    {
        switch (state)
        {
        case LucianActionState::Locomotion: return &Idle;
        case LucianActionState::CombatIdle: return &CombatIdle;
        case LucianActionState::RunTurn180: return &RunTurn180;
        case LucianActionState::DashForward: return &DashForward;
        case LucianActionState::DashBackward: return &DashBackward;
        case LucianActionState::AttackA: return &AttackA;
        case LucianActionState::AttackB: return &AttackB;
        case LucianActionState::AttackC: return &AttackC;
        case LucianActionState::HeavyAttack: return &HeavyAttack;
        case LucianActionState::AirHeavyAttack: return &AirHeavyAttack;
        case LucianActionState::JumpStart: return &JumpStart;
        case LucianActionState::DoubleJump: return &DoubleJump;
        case LucianActionState::Airborne: return &AirIdle;
        case LucianActionState::Landing: return &Land;
        default: return nullptr;
        }
    }

    // プレビュー用の初期再生方法。同じ素材を使う後続段階は動作側が開始時に適用する。
    const LucianActionPhaseSettings* FindAnimationPhase(LucianAnimationState animation) const
    {
        const LucianActionSettings* actions[] = {&Idle, &CombatIdle, &Walk, &Jog, &Run, &RunTurn180,
            &DashForward, &DashBackward, &AttackA, &AttackB, &AttackC, &JumpStart, &AirIdle, &Land,
            &HeavyAttack, &AirHeavyAttack};
        for (const LucianActionSettings* action : actions)
            for (const LucianActionPhaseSettings& phase : action->Phases)
                if (phase.Animation == animation) return &phase;
        return nullptr;
    }
    const LucianPlaybackSettings* FindPlayback(LucianAnimationState animation) const
    {
        const LucianActionPhaseSettings* phase = FindAnimationPhase(animation);
        return phase ? &phase->Playback : nullptr;
    }
};
