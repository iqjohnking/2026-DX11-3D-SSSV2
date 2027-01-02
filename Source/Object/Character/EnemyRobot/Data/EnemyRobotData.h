#pragma once

#include <string>
#include <SimpleMath.h>
#include "Object/Character/CharacterMovementComponent.h"
#include "Collision/AttackSettings.h"
#include "Object/Character/CounterWarningSettings.h"
#include "Object/Character/EnemyRobot/Action/EnemyRobotActionSettings.h"

/// 判定円柱の大きさと被弾時の点滅。距離はワールド単位。
struct EnemyRobotBodySettings
{
    float Radius = 0.0f;
    float Height = 0.0f;
    float HitFlashSeconds = 0.0f;
    // リニア RGB の点滅色。
    DirectX::SimpleMath::Vector3 HitFlashColor{};
};

/// 遠距離ロボットの射撃。距離はワールド単位、角度はラジアン。
struct EnemyRobotShootingSettings
{
    // この距離以内で射撃する。
    float AttackRange = 0.0f;
    // この距離より近いと後退する。
    float RetreatDistance = 0.0f;
    // パターンを撃ち終えるか中断してから、次のパターンを始められるまでの秒数。
    float CooldownSeconds = 0.0f;
    // 標的との向きの差がこの角度以内ならパターンを始める。
    float AimTolerance = 0.0f;
    // 発射位置。ロボットのローカル座標で、前方は -Z。反対の腕は x を反転した位置（浮遊型は交互、王は同時に撃つ）。
    DirectX::SimpleMath::Vector3 MuzzleOffset{};
    // 撃つパターン。assets/settings/bullet_patterns.json のパターン名。
    std::string Pattern;
    AttackSettings Attack{};
};

/// 出手を待つ間の動き。地上型だけが読む。距離はワールド単位。
struct EnemyRobotWaitingSettings
{
    // 標的の周りを回る円の半径と、回る速さ。
    float OrbitRadius = 0.0f;
    float OrbitSpeed = 0.0f;
    // 近接型だけ。この距離に入られたら順番を待たずに反撃する。
    float CounterRange = 0.0f;
    // 近接型だけ。出手した後、次の順番を取るまでの秒数。射撃型は冷却時間が同じ役目を持つ。
    float TurnIntervalSeconds = 0.0f;
};

/// 浮遊型の機体の前後の傾き。角度はラジアン、高さはワールド単位。正の角度は機首を上げる。
struct EnemyRobotTiltSettings
{
    float MaxAngle = 0.0f;
    float MoveAngle = 0.0f;
    float AngleSpeed = 0.0f;
    // 傾きの中心。足元からの高さで、モデルの底盤に合わせる。
    float PivotHeight = 0.0f;
};

/// 近接放電の開始条件と判定。球の中心はロボットの体の中心に合わせる。
struct EnemyRobotElectricAttackSettings
{
    float TriggerRange = 0.0f;
    float Radius = 0.0f;
    float ChargeSeconds = 0.0f;
    float ActiveSeconds = 0.0f;
    float RecoverySeconds = 0.0f;
    DirectX::SimpleMath::Color WarningColor{1.0f, 1.0f, 1.0f, 1.0f};
    CounterWarningSettings CounterWarning{};
    // 放電した瞬間に足元で出すエフェクト（particles.json の effects）。
    std::string DischargeEffect;
    AttackSettings Attack{};
};

/// 近戦の跳び蹴り。距離はワールド単位。溜めと蹴りの時刻は動作の通知（Takeoff・KickStart・KickEnd）で決める。
struct EnemyRobotJumpKickSettings
{
    // 標的までの水平距離がこの範囲なら使う。
    float MinRange = 0.0f;
    float MaxRange = 0.0f;
    // 跳ぶ距離の上限と、足元が上がる高さ。
    float MoveDistance = 0.0f;
    float JumpHeight = 0.0f;
    // 着地してから動けるまでの秒数。
    float RecoverySeconds = 0.0f;
    // 蹴り始めてから、次に蹴れるまでの秒数。
    float CooldownSeconds = 0.0f;
    // 足先の判定の球。位置は足元から正面と上へ測る。
    float HitForward = 0.0f;
    float HitHeight = 0.0f;
    float HitRadius = 0.0f;
    CounterWarningSettings CounterWarning{};
    AttackSettings Attack{};
};

/// 精密防御された時の崩れ方。近戦と王だけが読む。
struct EnemyRobotParrySettings
{
    // 崩れるまでに必要な精密防御の回数。崩れると数え直す。0 は崩れない。
    int RequiredCount = 0;
    // 崩れて動けない秒数。空中で防がれた時は着地してから数える。
    float VulnerableSeconds = 0.0f;
};

/// 近戦の局所回避。距離と時間の調整値は JSON だけから読む。
struct EnemyRobotMeleeAISettings
{
    float ProbeDistance = 0.0f;
    float CandidateAngleDegrees = 0.0f;
    float DirectionHoldSeconds = 0.0f;
    float DetourTimeoutSeconds = 0.0f;
    // 壁へ歩き続けてから、局所回避を始めるまでの秒数。
    float WallApproachSeconds = 0.0f;
    float StuckSeconds = 0.0f;
    float ProgressDistance = 0.0f;
    float RetrySeconds = 0.0f;
    float ThreatIntervalSeconds = 0.0f;
    float GroundProbeHeight = 0.0f;
    // 前方の着地面まで許容する落差。上りの判定範囲とは分ける。
    float MaxDropHeight = 0.0f;
};

/// 王だけの設定。色は見た目の乗算色、休みは一つの技を終えてから次の技までの秒数。
struct EnemyRobotBossSettings
{
    // リニア RGB の乗算色。白で元の色。
    DirectX::SimpleMath::Vector3 Tint{1.0f, 1.0f, 1.0f};
    float RestSeconds = 0.0f;
};

/// ロボットの体力・移動・判定・動作の設定と、近戦ロボット専用の設定。遠距離の射撃設定は別に扱う。
struct EnemyRobotData
{
    int MaxHealth = 1;
    // 標的を見失ってから、最後に見た位置を追い続ける秒数。
    float ChaseSeconds = 0.0f;
    // 元の場所へ戻る途中で、この秒数だけ近づけなければ、諦めてその場に止まる。
    float ReturnStuckSeconds = 0.0f;
    // 帰還先に着いたと見なす距離と、近づいたと見なす距離。
    float ReturnArrivalDistance = 0.0f;
    float ReturnProgressDistance = 0.0f;
    CharacterMovementComponent::Settings Movement{};
    EnemyRobotBodySettings Body{};
    // モデルの見た目の倍率。判定の大きさは Body で別に決める。
    float ModelScale = 1.0f;
    EnemyRobotActionSettingsSet Actions{};
    // 爆発して消えるときのエフェクト（particles.json の effects）。
    std::string DeathEffect;
    EnemyRobotElectricAttackSettings ElectricAttack{};
    EnemyRobotJumpKickSettings JumpKick{};
    EnemyRobotParrySettings Parry{};
    EnemyRobotMeleeAISettings MeleeAI{};
    // 近接型の電極に付ける常時発生と充電時のエフェクト。
    std::string RodArcEffect;
    std::string RodChargeEffect;
    float HoverReturnSpeed = 0.0f;
    // 浮遊型が保つ、真下の地形からの高さ。区域が別の高さを指定すればそちらを使う。
    float HoverHeightAboveGround = 0.0f;
    // 浮遊型の減速の強さ。目的地の手前で、速度を残りの距離×この値まで落とす。
    float FlightEaseRate = 0.0f;
    // 浮遊型だけが読む。他の型は傾かない。
    EnemyRobotTiltSettings Tilt{};
    EnemyRobotWaitingSettings Waiting{};
};
