#pragma once

#include <string>
#include <SimpleMath.h>
#include "CharacterMovementComponent.h"
#include "Collider.h"
#include "EnemyRobotActionSettings.h"
#include "EnemyRobotAnimationDefinition.h"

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
    // 射撃開始から次の射撃を始められるまでの秒数。
    float CooldownSeconds = 0.0f;
    // 標的との向きの差がこの角度以内なら射撃を始める。
    float AimTolerance = 0.0f;
    float ProjectileSpeed = 0.0f;
    float ProjectileLifetimeSeconds = 0.0f;
    // 発射位置。ロボットのローカル座標で、前方は -Z。
    DirectX::SimpleMath::Vector3 MuzzleOffset{};
    float ProjectileRadius = 0.0f;
    // 弾の外見。assets/settings/bullet_styles.json の種類名と、色に掛ける倍率。
    std::string ProjectileStyle;
    float ProjectileIntensity = 1.0f;
    AttackSettings Attack{};
};

// ロボットの資料檔（assets/settings/enemy_robot*.json）から読み込む共通の調整値一式。
struct EnemyRobotData
{
    int MaxHealth = 1;
    CharacterMovementComponent::Settings Movement{};
    EnemyRobotBodySettings Body{};
    EnemyRobotActionSettingsSet Actions{};
};

// ロボットの資料檔を読み込む。失敗時は false と鍵の位置を含む error を返し、出力を変更しない。
namespace EnemyRobotDataLoader
{
    constexpr const char* kCharacterPath = "assets/settings/enemy_robot.json";
    constexpr const char* kRangedCharacterPath = "assets/settings/enemy_robot_ranged.json";
    constexpr const char* kAnimationPath = "assets/anim/enemy_robot_animations.json";

    // 共通の鍵だけを持つ資料檔を読む。
    bool LoadCharacter(const char* path, EnemyRobotData& outData, std::string& error);
    // 共通の鍵に加えて shooting を持つ遠距離ロボットの資料檔を読む。
    bool LoadRangedCharacter(EnemyRobotData& outData, EnemyRobotShootingSettings& outShooting, std::string& error);
    bool LoadAnimations(EnemyRobotAnimationDefinitionSet& outAnimations, std::string& error);
}
