#pragma once

#include <cstddef>
#include <string>
#include <vector>

enum class LucianAnimationState : std::size_t
{
    Idle, CombatIdle, Walk, Jog, Run, RunTurn180, DashForward, DashBackward,
    AttackA, AttackARecovery, AttackB, AttackBRecovery, AttackC, JumpStart, AirIdle, Land,
    HeavyAttack, AirHeavyAttack,
    Count,
};

// 動作がアニメーションへ要求する再生方法。値は動作側（assets/settings/lucian.json の phases[].playback）が持つ。
struct LucianPlaybackSettings
{
    bool IsValid() const;

    // 素材の再生速度。Animation で終わる段階の長さは再生範囲÷速度になる。指定した秒数は速度に影響されない。
    float PlaybackSpeed = 1.0f;
    // クリップ全体の 0～1。Hold で停止しても動作終了にはしない。
    float StartNormalizedTime = 0.0f;
    float HoldNormalizedTime = 1.0f;
};

// 素材そのものの性質。どの動作が再生しても変わらない値だけを持つ。開始条件・移動・連段は動作側、
// 混合時間などの転場は assets/animation_settings/lucian_animation_transitions.json に置く。
// 調整値は assets/animation_settings/lucian_animations.json の defaults と各状態の差分に置く。
struct LucianAnimationDefinition
{
    bool IsValid() const;
    // ループ素材は途中で止められないため、停止位置を指定する再生方法とは組み合わせられない。
    bool IsCompatible(const LucianPlaybackSettings& playback) const { return !IsLooping || playback.HoldNormalizedTime >= 1.0f; }

    std::string AnimationFile;
    bool IsLooping = false;
    bool IsFootIKEnabled = false;
    // 共通 IK 設定に対する下限。0 は範囲を広げない。
    float FootIKSearchDown = 0.0f;
    float FootIKContactRange = 0.0f;
    float ModelYawOffsetDegrees = 0.0f;
};

// 各動作の素材・表示定義を値で保持する。再生中の状態や読込済み資源は含めない。
struct LucianAnimationDefinitionSet
{
    static constexpr const char* kDirectory = "assets/model/DrHeart_Lucian_SF/";

    LucianAnimationDefinition Idle;
    LucianAnimationDefinition CombatIdle;
    LucianAnimationDefinition Walk;
    LucianAnimationDefinition Jog;
    LucianAnimationDefinition Run;
    LucianAnimationDefinition RunTurn180;
    LucianAnimationDefinition DashForward;
    LucianAnimationDefinition DashBackward;
    LucianAnimationDefinition AttackA;
    LucianAnimationDefinition AttackARecovery;
    LucianAnimationDefinition AttackB;
    LucianAnimationDefinition AttackBRecovery;
    LucianAnimationDefinition AttackC;
    LucianAnimationDefinition JumpStart;
    LucianAnimationDefinition AirIdle;
    LucianAnimationDefinition Land;
    LucianAnimationDefinition HeavyAttack;
    LucianAnimationDefinition AirHeavyAttack;

    // 定義のない状態は nullptr。呼び出し側で確認する。
    const LucianAnimationDefinition* Find(LucianAnimationState state) const
    {
        switch (state)
        {
        case LucianAnimationState::Idle: return &Idle;
        case LucianAnimationState::CombatIdle: return &CombatIdle;
        case LucianAnimationState::Walk: return &Walk;
        case LucianAnimationState::Jog: return &Jog;
        case LucianAnimationState::Run: return &Run;
        case LucianAnimationState::RunTurn180: return &RunTurn180;
        case LucianAnimationState::DashForward: return &DashForward;
        case LucianAnimationState::DashBackward: return &DashBackward;
        case LucianAnimationState::AttackA: return &AttackA;
        case LucianAnimationState::AttackARecovery: return &AttackARecovery;
        case LucianAnimationState::AttackB: return &AttackB;
        case LucianAnimationState::AttackBRecovery: return &AttackBRecovery;
        case LucianAnimationState::AttackC: return &AttackC;
        case LucianAnimationState::JumpStart: return &JumpStart;
        case LucianAnimationState::AirIdle: return &AirIdle;
        case LucianAnimationState::Land: return &Land;
        case LucianAnimationState::HeavyAttack: return &HeavyAttack;
        case LucianAnimationState::AirHeavyAttack: return &AirHeavyAttack;
        default: return nullptr;
        }
    }

};
