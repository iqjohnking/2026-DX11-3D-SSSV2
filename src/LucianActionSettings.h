#pragma once

#include <cstddef>
#include <string>

enum class LucianAnimationState : std::size_t
{
    Idle, CombatIdle, Walk, Jog, Run, RunTurn180, DashForward, DashBackward,
    AttackA, AttackARecovery, AttackB, AttackBRecovery, AttackC, JumpStart, AirIdle, Land,
    Count,
};

// 一つの動作の設定。省略した項目はこの既定値を使い、実行側は必要な項目を読む。
// 速度・距離はワールド単位、時間は秒、NormalizedTime と ComboGate は再生率 0～1。
struct LucianActionSettings
{
    std::string AnimationFile;
    bool Loop = false;
    float PlaybackSpeed = 1.0f;
    float BlendSeconds = 0.15f;
    bool FootIKEnabled = true;
    float FootIKDownwardReach = 0.0f;
    float ModelYawOffsetDegrees = 0.0f;

    float StartSpeed = 0.0f;
    float MaxSpeed = 0.0f;
    float Acceleration = 0.0f;
    float Deceleration = 0.0f;
    float TurnDegreesPerSecond = 720.0f;
    // V1 の曲線旋回時の最低速度比。
    float MinimumTurnSpeedScale = 0.35f;
    // 閃避の実行時間。攻撃 C と収刀はクリップの長さを上限にする。
    float DurationSeconds = 0.0f;
    float AccelerationSeconds = 0.0f;
    float DecelerationSeconds = 0.0f;

    float ForwardDistance = 0.0f;
    float MoveStartNormalizedTime = 0.2f;
    float MoveEndNormalizedTime = 0.5f;

    float TimeoutSeconds = 0.0f;
    float DirectionMemorySeconds = 0.0f;
    float DirectionDot = -0.5f;
    float TurnSeconds = 0.12f;
    float ComboInputLeadSeconds = 0.12f;
    float ComboGate = 1.0f;
    float MoveCancelTailSeconds = 0.0f;
    float JumpVelocity = 8.5f;
    // 秒数で失効する先行入力。0 は無効。攻撃は ComboInputLeadSeconds を使う。
    float InputBufferSeconds = 0.0f;
};

// キャラクターが所有する編集用データ。動作ごとの初期値も各メンバーの近くに置く。
struct LucianActions
{
    // 行動ごとの設定。省略した項目は LucianActionSettings の既定値を使う。
    LucianActionSettings Idle =
    {
        .AnimationFile = "DX11_Lucian_SF_Idel_Anim.fbx",
        .Loop = true,
    };
    LucianActionSettings CombatIdle =
    {
        .AnimationFile = "DX11_Lucian_SF_Sword_Idle_Anim.fbx",
        .Loop = true,
        .BlendSeconds = 0.15f,
        .FootIKDownwardReach = 0.75f,
        .TimeoutSeconds = 3.0f,
    };
    LucianActionSettings Walk =
    {
        .AnimationFile = "DX11_Lucian_SF_Jog_Fwd_Loop_Anim.fbx",
        .Loop = true,
        .PlaybackSpeed = 0.6f,
        .StartSpeed = 1.0f,
        .MaxSpeed = 3.0f,
        .Acceleration = 9.0f,
        .TurnDegreesPerSecond = 1080.0f,
        .MinimumTurnSpeedScale = 0.25f,
    };
    LucianActionSettings Jog =
    {
        .AnimationFile = "DX11_Lucian_SF_Jog_Fwd_Loop_Anim.fbx",
        .Loop = true,
        .PlaybackSpeed = 1.2f,
        .StartSpeed = 6.0f,
        .MaxSpeed = 6.0f,
    };
    LucianActionSettings Run =
    {
        .AnimationFile = "DX11_Lucian_SF_RunFast_Anim.fbx",
        .Loop = true,
        .StartSpeed = 9.0f,
        .MaxSpeed = 9.0f,
        .MinimumTurnSpeedScale = 0.5f,
        .DirectionMemorySeconds = 0.25f,
    };
    LucianActionSettings RunTurn180 =
    {
        .AnimationFile = "DX11_Lucian_SF_RunTurnL180_Anim.fbx",
        .PlaybackSpeed = 1.5f,
    };
    LucianActionSettings DashForward =
    {
        .AnimationFile = "DX11_Lucian_SF_DashFoward_Anim.fbx",
        .FootIKEnabled = false,
        .MaxSpeed = 12.0f,
        .DurationSeconds = 0.7f,
        .AccelerationSeconds = 0.08f,
        .DecelerationSeconds = 0.18f,
        // 仮の値。実機で調整する。
        .InputBufferSeconds = 0.15f,
    };
    LucianActionSettings DashBackward =
    {
        .AnimationFile = "DX11_Lucian_SF_DashBackward_Anim.fbx",
        .ModelYawOffsetDegrees = 90.0f,
        .MaxSpeed = 12.0f,
        .DurationSeconds = 0.7f,
        .AccelerationSeconds = 0.08f,
        .DecelerationSeconds = 0.18f,
        // 仮の値。実機で調整する。
        .InputBufferSeconds = 0.15f,
    };
    LucianActionSettings AttackA =
    {
        .AnimationFile = "DX11_Lucian_SF_Sword_Regular_A_Anim.fbx",
        .ForwardDistance = 1.2f,
        .MoveStartNormalizedTime = 0.1f,
        .MoveEndNormalizedTime = 0.3f,
    };
    LucianActionSettings AttackARecovery =
    {
        .AnimationFile = "DX11_Lucian_SF_Sword_Regular_A_Rec_Anim.fbx",
        .DurationSeconds = 0.5f,
        .MoveCancelTailSeconds = 0.1f,
    };
    LucianActionSettings AttackB =
    {
        .AnimationFile = "DX11_Lucian_SF_Sword_Regular_B_Anim.fbx",
        .ForwardDistance = 1.0f,
        .MoveStartNormalizedTime = 0.1f,
        .MoveEndNormalizedTime = 0.3f,
        .ComboGate = 0.8f,
    };
    LucianActionSettings AttackBRecovery =
    {
        .AnimationFile = "DX11_Lucian_SF_Sword_Regular_B_Rec_Anim.fbx",
        .DurationSeconds = 0.8f,
        .MoveCancelTailSeconds = 0.1f,
    };
    LucianActionSettings AttackC =
    {
        .AnimationFile = "DX11_Lucian_SF_Sword_Regular_C_Anim.fbx",
        .PlaybackSpeed = 1.2f,
        .DurationSeconds = 1.5f,
        .ForwardDistance = 2.0f,
        .MoveStartNormalizedTime = 0.1f,
        .MoveEndNormalizedTime = 0.3f,

    };
    LucianActionSettings JumpStart =
    {
        .AnimationFile = "DX11_Lucian_SF_NinjaJump_Start_Anim.fbx",
        // 仮の値。実機で調整する。
        .InputBufferSeconds = 0.1f,
    };
    LucianActionSettings AirIdle =
    {
        .AnimationFile = "DX11_Lucian_SF_NinjaJump_Idle_Loop_Anim.fbx",
        .Loop = true,
        .MaxSpeed = 9.0f,
    };
    LucianActionSettings Land =
    {
        .AnimationFile = "DX11_Lucian_SF_NinjaJump_Land_Anim.fbx",
    };

    // 二段ジャンプは JumpStart の素材と再生設定を共有し、初速だけ独立して調整する。
    LucianActionSettings DoubleJump{};

    // 未実装。設定を追加するだけでは行動を開始しない。
    LucianActionSettings HeavyAttackCharge{};
    LucianActionSettings HeavyAttack{};
    LucianActionSettings PodGrab{};
    LucianActionSettings PodHold{};
    LucianActionSettings PodRelease{};
    LucianActionSettings SelfDestruct{};
    LucianActionSettings Dead{};

    float Gravity = -24.0f;

    const LucianActionSettings* Find(LucianAnimationState state) const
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
