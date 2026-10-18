#pragma once

#include <cstddef>
#include <SimpleMath.h>
#include "Collider.h"

enum class LucianActionState
{
    Locomotion, CombatIdle, RunTurn180, DashForward, DashBackward,
    AttackA, AttackARecovery, AttackB, AttackBRecovery, AttackC,
    HeavyAttackCharge, HeavyAttack, JumpStart, Airborne, Landing, DoubleJump,
    PodGrab, PodHold, PodRelease, SelfDestruct, Dead,
};

// 一動作の完全な設定。コンストラクターで共通初期値を与え、各動作で必要な項目を変更する。
// 速度・距離はワールド単位、時間は秒、NormalizedTime と ComboGate は再生率 0～1。
struct LucianActionSettings
{
    LucianActionSettings();

    // V1 の判定形状を初期値にする。Actor の局所座標で、前進窓とは独立。
    DirectX::SimpleMath::Vector3 AttackHitboxCenter;
    float AttackHitboxRadius;
    AttackSettings Attack; // ダメージ・方向規則・被弾反応。判定の有効期間とは独立。

    float StartSpeed;
    float MaxSpeed;
    float Acceleration;
    float Deceleration;
    float TurnDegreesPerSecond;
    // V1 の曲線旋回時の最低速度比。
    float MinimumTurnSpeedScale;
    // 閃避の実行時間。攻撃 C と収刀はクリップの長さを上限にする。
    float DurationSeconds;
    float AccelerationSeconds;
    float DecelerationSeconds;

    // 接地中に、この動作の移動で崖から落ちることを許可する。アニメーション設定ではない。
    bool AllowLedgeFall;
    float ForwardDistance;
    float MoveStartNormalizedTime;
    float MoveEndNormalizedTime;

    float TimeoutSeconds;
    float DirectionMemorySeconds;
    float DirectionDot;
    float TurnSeconds;
    float ComboInputLeadSeconds;
    float ComboGate;
    float MoveCancelTailSeconds;
    float JumpVelocity;
    // 秒数で失効する先行入力。0 は無効。攻撃は ComboInputLeadSeconds を使う。
    float InputBufferSeconds;
};

// 各動作の完全な設定を保持する集合。個別の初期値は LucianActionController.cpp に置く。
struct LucianActionSettingsSet
{
    LucianActionSettingsSet();

    LucianActionSettings Idle;
    LucianActionSettings CombatIdle;
    LucianActionSettings Walk;
    LucianActionSettings Jog;
    LucianActionSettings Run;
    LucianActionSettings RunTurn180;
    LucianActionSettings DashForward;
    LucianActionSettings DashBackward;
    LucianActionSettings AttackA;
    LucianActionSettings AttackARecovery;
    LucianActionSettings AttackB;
    LucianActionSettings AttackBRecovery;
    LucianActionSettings AttackC;
    LucianActionSettings JumpStart;
    LucianActionSettings AirIdle;
    LucianActionSettings Land;
    // 二段ジャンプは初速だけ独立して調整する。素材の選択は再生との接続側が担当する。
    LucianActionSettings DoubleJump;
    // 未実装。設定を追加するだけでは行動を開始しない。
    LucianActionSettings HeavyAttackCharge;
    LucianActionSettings HeavyAttack;
    LucianActionSettings PodGrab;
    LucianActionSettings PodHold;
    LucianActionSettings PodRelease;
    LucianActionSettings SelfDestruct;
    LucianActionSettings Dead;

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
