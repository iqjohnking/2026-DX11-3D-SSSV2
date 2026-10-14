#pragma once

#include <cstddef>
#include <string>
#include <vector>
#include "AnimationPlaybackEvent.h"

enum class LucianAnimationState : std::size_t
{
    Idle, CombatIdle, Walk, Jog, Run, RunTurn180, DashForward, DashBackward,
    AttackA, AttackARecovery, AttackB, AttackBRecovery, AttackC, JumpStart, AirIdle, Land,
    Count,
};

// 表示と素材の時刻だけを設定する。開始条件・移動・連段は動作側に置く。
struct LucianAnimationSettings
{
    std::string AnimationFile;
    bool Loop = false;
    float PlaybackSpeed = 1.0f;
    float BlendSeconds = 0.15f;
    bool FootIKEnabled = true;
    float FootIKDownwardReach = 0.0f;
    float ModelYawOffsetDegrees = 0.0f;
    std::vector<AnimationEventMarker> Events;
};

struct LucianAnimations
{
    LucianAnimationSettings Idle =
    {
        .AnimationFile = "DX11_Lucian_SF_Idel_Anim.fbx",
        .Loop = true,
        //.FootIKEnabled = false,
    };
    LucianAnimationSettings CombatIdle =
    {
        .AnimationFile = "DX11_Lucian_SF_Sword_Idle_Anim.fbx",
        .Loop = true,
        .BlendSeconds = 0.15f,
        .FootIKDownwardReach = 0.75f,
    };
    LucianAnimationSettings Walk =
    {
        .AnimationFile = "DX11_Lucian_SF_Jog_Fwd_Loop_Anim.fbx",
        .Loop = true,
        .PlaybackSpeed = 0.6f,
    };
    LucianAnimationSettings Jog =
    {
        .AnimationFile = "DX11_Lucian_SF_Jog_Fwd_Loop_Anim.fbx",
        .Loop = true,
        .PlaybackSpeed = 1.2f,
    };
    LucianAnimationSettings Run =
    {
        .AnimationFile = "DX11_Lucian_SF_RunFast_Anim.fbx",
        .Loop = true,
        .PlaybackSpeed = 1.2f,
    };
    LucianAnimationSettings RunTurn180 =
    {
        .AnimationFile = "DX11_Lucian_SF_RunTurnL180_Anim.fbx",
        .PlaybackSpeed = 1.5f,
    };
    LucianAnimationSettings DashForward =
    {
        .AnimationFile = "DX11_Lucian_SF_DashFoward_Anim.fbx",
        .FootIKEnabled = false,
    };
    LucianAnimationSettings DashBackward =
    {
        .AnimationFile = "DX11_Lucian_SF_DashBackward_Anim.fbx",
        .ModelYawOffsetDegrees = 90.0f,
    };
    // 判定窓は V1 の 0.20～0.65 を初期値として使う。前進窓とは独立。
    // イベント名と位置をここで編集する。再生中の変更は次回開始から反映する。
    LucianAnimationSettings AttackA =
    {
        .AnimationFile = "DX11_Lucian_SF_Sword_Regular_A_Anim.fbx",
        .Events = {{0.20, "HitboxOn"}, {0.65, "HitboxOff"}},
    };
    LucianAnimationSettings AttackARecovery =
    {
        .AnimationFile = "DX11_Lucian_SF_Sword_Regular_A_Rec_Anim.fbx",
    };
    LucianAnimationSettings AttackB =
    {
        .AnimationFile = "DX11_Lucian_SF_Sword_Regular_B_Anim.fbx",
        .Events = {{0.20, "HitboxOn"}, {0.65, "HitboxOff"}},
    };
    LucianAnimationSettings AttackBRecovery =
    {
        .AnimationFile = "DX11_Lucian_SF_Sword_Regular_B_Rec_Anim.fbx",
    };
    LucianAnimationSettings AttackC =
    {
        .AnimationFile = "DX11_Lucian_SF_Sword_Regular_C_Anim.fbx",
        .PlaybackSpeed = 1.2f,
        .Events = {{0.20, "HitboxOn"}, {0.65, "HitboxOff"}},
    };
    LucianAnimationSettings JumpStart =
    {
        .AnimationFile = "DX11_Lucian_SF_NinjaJump_Start_Anim.fbx",
    };
    LucianAnimationSettings AirIdle =
    {
        .AnimationFile = "DX11_Lucian_SF_NinjaJump_Idle_Loop_Anim.fbx",
        .Loop = true,
    };
    LucianAnimationSettings Land =
    {
        .AnimationFile = "DX11_Lucian_SF_NinjaJump_Land_Anim.fbx",
        .PlaybackSpeed = 1.5f,
    };

    const LucianAnimationSettings* Find(LucianAnimationState state) const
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
        default: return nullptr;
        }
    }
};
