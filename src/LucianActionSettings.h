#pragma once

#include <cstddef>
#include <SimpleMath.h>
#include "Collider.h"

enum class LucianActionState
{
    Locomotion, CombatIdle, RunTurn180, DashForward, DashBackward,
    AttackA, AttackARecovery, AttackB, AttackBRecovery, AttackC,
    HeavyAttackCharge, HeavyAttack, AirHeavyAttack, JumpStart, Airborne, Landing, DoubleJump,
    PodGrab, PodHold, PodRelease, SelfDestruct, Dead,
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
    // 閃避の実行時間。攻撃 C と収刀はクリップの長さを上限にする。
    float DurationSeconds = 0.0f;
    float AccelerationSeconds = 0.0f;
    float DecelerationSeconds = 0.0f;

    // 接地中に、この動作の移動で崖から落ちることを許可する。アニメーション設定ではない。
    bool AllowLedgeFall = false;
    float ForwardDistance = 0.0f;
    float MoveStartNormalizedTime = 0.0f;
    float MoveEndNormalizedTime = 1.0f;

    float TimeoutSeconds = 0.0f;
    float DirectionMemorySeconds = 0.0f;
    float DirectionDot = 0.0f;
    float TurnSeconds = 0.0f;
    float ComboInputLeadSeconds = 0.0f;
    float ComboGate = 1.0f;
    float MoveCancelTailSeconds = 0.0f;
    // JumpStart は接地ジャンプ、DoubleJump は空中ジャンプの初速。他の動作では使わない。
    float JumpVelocity = 0.0f;
    // 秒数で失効する先行入力。0 は無効。攻撃は ComboInputLeadSeconds を使う。
    float InputBufferSeconds = 0.0f;
};

// 空中重攻撃の専用設定。攻撃部分は actions.AirHeavyAttack、上昇と落下は airHeavyAttack に置く。
struct LucianAirHeavyAttackSettings
{
    LucianActionSettings Combat;
    float RiseHeight = 0.0f;
    float RiseSeconds = 0.0f;
    float HoverSeconds = 0.0f;
    float FallSpeed = 0.0f;
    float LandingHoldSeconds = 0.0f;
};

// 各動作の完全な設定を保持する集合。値は LucianDataLoader が資料檔から作る。
struct LucianActionSettingsSet
{
    // 全動作の範囲と相互条件を確認する。
    bool IsValid() const;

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
    LucianAirHeavyAttackSettings AirHeavyAttack;
    LucianActionSettings HeavyAttack;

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
        case LucianActionState::AttackARecovery: return &AttackARecovery;
        case LucianActionState::AttackB: return &AttackB;
        case LucianActionState::AttackBRecovery: return &AttackBRecovery;
        case LucianActionState::AttackC: return &AttackC;
        case LucianActionState::HeavyAttack: return &HeavyAttack;
        case LucianActionState::AirHeavyAttack: return &AirHeavyAttack.Combat;
        case LucianActionState::JumpStart: return &JumpStart;
        case LucianActionState::Airborne: return &AirIdle;
        case LucianActionState::Landing: return &Land;
        default: return nullptr;
        }
    }

};
