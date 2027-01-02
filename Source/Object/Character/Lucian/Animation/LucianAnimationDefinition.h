#pragma once

#include <cstddef>
#include <string>
#include <vector>

/// Lucian が再生する素材の識別子。動作の段階と自由移動の両方から使う。
enum class LucianAnimationState : std::size_t
{
    Idle, CombatIdle, Walk, Jog, Run, RunTurn180, DashForward, DashBackward,
    AttackA, AttackARecovery, AttackB, AttackBRecovery, AttackC, JumpStart, AirIdle, Land,
    HeavyAttack, AirHeavyAttack, SpinAttack, AirAttackA, AirAttackB, AirAttackC, AirFloat, Dying, JustEvade, JustEvadeAttack, RunToStop, DroneBeam, AirDroneBeam, LaunchAttack, LaunchRiseAttack, SlamAttack, Guard,
    Count,
};

/// ActionがAnimationへ要求する再生方法。値はAction側（assets/settings/lucian.json の phases[].playback）が持つ。
struct LucianPlaybackSettings
{
    bool IsValid() const;

    // 素材の再生速度。Animation で終わるPhaseの長さは再生範囲÷速度になる。指定した秒数は速度に影響されない。
    float PlaybackSpeed = 1.0f;
    // クリップ全体の 0～1。StopClipRatio で止まってもActionは終えない（JSON は startClipRatio／holdClipRatio）。
    float StartClipRatio = 0.0f;
    float StopClipRatio = 1.0f;
};

// 素材そのものの性質。どのActionが再生しても変わらない値だけを持つ。開始条件・移動・連段はAction側、
// 混合時間などの遷移は assets/settings/lucian_animation_transitions.json に置く。
// 調整値は assets/settings/lucian_animations.json の defaults と各状態の差分に置く。
struct LucianAnimationDefinition
{
    bool IsValid() const;
    // ループ素材は途中で止められないため、停止位置を指定する再生方法とは組み合わせられない。
    bool IsCompatible(const LucianPlaybackSettings& playback) const { return !IsLooping || playback.StopClipRatio >= 1.0f; }

    std::string AnimationFile;
    // 左右を鏡像にした同じ素材（空なら無し）。振り出している足（次に着地する足）に合わせて再生する方を選ぶ（RunToStop）。
    std::string MirrorAnimationFile;
    bool IsLooping = false;
    bool IsFootIKEnabled = false;
    // 共通 IK 設定に対する下限。0 は範囲を広げない。
    float FootIKMinContactRange = 0.0f;
    float ModelYawOffsetDegrees = 0.0f;
};

/// アニメーション状態ごとの素材と表示設定を保持する。
struct LucianAnimationDefinitionSet
{
    static constexpr const char* kDirectory = "assets/model/DrHeart_Lucian_SF/Anim/";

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
    // 固定姿勢の回転斬り。地上の回転派生が使う。
    LucianAnimationDefinition SpinAttack;
    LucianAnimationDefinition AirAttackA;
    LucianAnimationDefinition AirAttackB;
    LucianAnimationDefinition AirAttackC;
    LucianAnimationDefinition AirFloat;
    LucianAnimationDefinition Dying;
    LucianAnimationDefinition JustEvade;
    LucianAnimationDefinition JustEvadeAttack;
    LucianAnimationDefinition RunToStop;
    LucianAnimationDefinition DroneBeam;
    LucianAnimationDefinition AirDroneBeam;
    LucianAnimationDefinition LaunchAttack;
    LucianAnimationDefinition LaunchRiseAttack;
    LucianAnimationDefinition SlamAttack;
    LucianAnimationDefinition Guard;

    // 定義のない状態は nullptr。呼び出し側で確認する。対応は LucianActionTable::kAnimations。
    const LucianAnimationDefinition* Find(LucianAnimationState animationState) const;
};
