#pragma once

#include <cstddef>
#include <string>
#include <vector>
#include "AnimationPlaybackEvent.h"

enum class LucianAnimationState : std::size_t
{
    Idle, CombatIdle, Walk, Jog, Run, RunTurn180, DashForward, DashBackward,
    AttackA, AttackARecovery, AttackB, AttackBRecovery, AttackC, JumpStart, AirIdle, Land,
    HeavyAttack, AirHeavyAttack,
    Count,
};

// 素材と表示の定義。利用前に AnimationFile が必須。開始条件・移動・連段は動作側に置く。
// 調整値は assets/anim/lucian_animations.json の defaults と各状態の差分に置く。
struct LucianAnimationDefinition
{
    bool IsValid() const;

    std::string AnimationFile;
    bool Loop = false;
    // 空中重攻撃は通常の攻撃 C の速度に空中倍率を掛けた実効速度を入れる。
    float PlaybackSpeed = 1.0f;
    // クリップ全体の 0～1。Hold で停止しても動作終了にはしない。
    float StartNormalizedTime = 0.0f;
    float HoldNormalizedTime = 1.0f;
    // 空中重攻撃では、着地待機後の Combat Idle への混合時間に使う。
    float BlendSeconds = 0.0f;
    bool FootIKEnabled = false;
    // 共通 IK 設定に対する下限。0 は範囲を広げない。
    float FootIKSearchDown = 0.0f;
    float FootIKContactRange = 0.0f;
    float ModelYawOffsetDegrees = 0.0f;
    std::vector<AnimationEventMarker> Events;
};

// 各動作の素材・表示定義を値で保持する。再生中の状態や読込済み資源は含めない。
struct LucianAnimationDefinitionSet
{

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
