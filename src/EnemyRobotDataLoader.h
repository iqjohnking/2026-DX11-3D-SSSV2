#pragma once

#include <string>
#include <SimpleMath.h>
#include "CharacterMovementComponent.h"
#include "EnemyRobotActionController.h"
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

// assets/settings/enemy_robot.json から読み込むロボットの調整値一式。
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
    constexpr const char* kAnimationPath = "assets/anim/enemy_robot_animations.json";

    bool LoadCharacter(EnemyRobotData& outData, std::string& error);
    bool LoadAnimations(EnemyRobotAnimationDefinitionSet& outAnimations, std::string& error);
}
