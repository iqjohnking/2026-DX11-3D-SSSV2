#pragma once

#include <string>
#include <SimpleMath.h>
#include "Object/Character/CharacterMovementComponent.h"
#include "Collision/AttackSettings.h"
#include "Object/Character/EnemyRobot/Action/EnemyRobotActionSettings.h"

// 判定円柱の大きさと被弾時の点滅。距離はワールド単位。
struct EnemyRobotBodySettings
{
    float Radius = 0.0f;
    float Height = 0.0f;
    float HitFlashSeconds = 0.0f;
    // リニア RGB の点滅色。
    DirectX::SimpleMath::Vector3 HitFlashColor{};
};

// 遠距離ロボットの射撃。距離はワールド単位、角度はラジアン。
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
    // 発射位置。ロボットのローカル座標で、前方は -Z。
    DirectX::SimpleMath::Vector3 MuzzleOffset{};
    // 撃つパターン。assets/settings/bullet_patterns.json のパターン名。
    std::string Pattern;
    AttackSettings Attack{};
};

// ロボットの設定ファイル（assets/settings/enemy_robot*.json）から読み込む共通の調整値一式。
struct EnemyRobotData
{
    int MaxHealth = 1;
    CharacterMovementComponent::Settings Movement{};
    EnemyRobotBodySettings Body{};
    EnemyRobotActionSettingsSet Actions{};
};
