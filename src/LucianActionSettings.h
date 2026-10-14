#pragma once

#include <cstddef>
#include <SimpleMath.h>

enum class LucianActionState
{
    Locomotion, CombatIdle, RunTurn180, DashForward, DashBackward,
    AttackA, AttackARecovery, AttackB, AttackBRecovery, AttackC,
    HeavyAttackCharge, HeavyAttack, JumpStart, Airborne, Landing, DoubleJump,
    PodGrab, PodHold, PodRelease, SelfDestruct, Dead,
};

// 一つの動作の設定。省略した項目はこの既定値を使い、実行側は必要な項目を読む。
// 速度・距離はワールド単位、時間は秒、NormalizedTime と ComboGate は再生率 0～1。
struct LucianActionSettings
{
    // V1 の判定形状を初期値にする。Actor の局所座標で、前進窓とは独立。
    DirectX::SimpleMath::Vector3 AttackHitboxCenter{ 0.0f, 0.9f, -1.0f };
    float AttackHitboxRadius = 0.86f;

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
    };
    LucianActionSettings CombatIdle =
    {
        .TimeoutSeconds = 3.0f,
    };
    LucianActionSettings Walk =
    {
        .StartSpeed = 1.0f,
        .MaxSpeed = 3.0f,
        .Acceleration = 9.0f,
        .TurnDegreesPerSecond = 1080.0f,
        .MinimumTurnSpeedScale = 0.25f,
    };
    LucianActionSettings Jog =
    {
        .StartSpeed = 6.0f,
        .MaxSpeed = 6.0f,
    };
    LucianActionSettings Run =
    {
        .StartSpeed = 9.0f,
        .MaxSpeed = 9.0f,
        .MinimumTurnSpeedScale = 0.5f,
        .DirectionMemorySeconds = 0.25f,
    };
    LucianActionSettings RunTurn180 =
    {
    };
    LucianActionSettings DashForward =
    {
        .MaxSpeed = 12.0f,
        .DurationSeconds = 0.7f,
        .AccelerationSeconds = 0.08f,
        .DecelerationSeconds = 0.18f,
        // 仮の値。実機で調整する。
        .InputBufferSeconds = 0.15f,
    };
    LucianActionSettings DashBackward =
    {
        .MaxSpeed = 12.0f,
        .DurationSeconds = 0.7f,
        .AccelerationSeconds = 0.08f,
        .DecelerationSeconds = 0.18f,
        // 仮の値。実機で調整する。
        .InputBufferSeconds = 0.15f,
    };
    LucianActionSettings AttackA =
    {
        .ForwardDistance = 1.2f,
        .MoveStartNormalizedTime = 0.1f,
        .MoveEndNormalizedTime = 0.3f,
    };
    LucianActionSettings AttackARecovery =
    {
        .DurationSeconds = 0.5f,
        .MoveCancelTailSeconds = 0.1f,
    };
    LucianActionSettings AttackB =
    {
        .ForwardDistance = 1.0f,
        .MoveStartNormalizedTime = 0.1f,
        .MoveEndNormalizedTime = 0.3f,
        .ComboGate = 0.8f,
    };
    LucianActionSettings AttackBRecovery =
    {
        .DurationSeconds = 0.8f,
        .MoveCancelTailSeconds = 0.1f,
    };
    LucianActionSettings AttackC =
    {
        .DurationSeconds = 1.5f,
        .ForwardDistance = 2.0f,
        .MoveStartNormalizedTime = 0.1f,
        .MoveEndNormalizedTime = 0.3f,

    };
    LucianActionSettings JumpStart =
    {
        // 仮の値。実機で調整する。
        .InputBufferSeconds = 0.1f,
    };
    LucianActionSettings AirIdle =
    {
        .MaxSpeed = 9.0f,
    };
    LucianActionSettings Land =
    {
        .DurationSeconds = 0.20f,
    };

    // 二段ジャンプは初速だけ独立して調整する。素材の選択は再生との接続側が担当する。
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
        case LucianActionState::AttackARecovery: return &AttackARecovery;
        case LucianActionState::AttackB: return &AttackB;
        case LucianActionState::AttackBRecovery: return &AttackBRecovery;
        case LucianActionState::AttackC: return &AttackC;
        case LucianActionState::JumpStart: return &JumpStart;
        case LucianActionState::Airborne: return &AirIdle;
        case LucianActionState::Landing: return &Land;
        default: return nullptr;
        }
    }
};
