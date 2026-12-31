#pragma once

#include <string>
#include "Object/Character/EnemyRobot/Data/EnemyRobotData.h"
#include "Object/Character/EnemyRobot/Animation/EnemyRobotAnimationDefinition.h"

/// ロボットの設定を読み込む。失敗時は false と理由を返し、出力を変更しない。
namespace EnemyRobotDataLoader
{
    constexpr const char* kCharacterPath = "assets/settings/enemy_robot.json";
    constexpr const char* kRangedCharacterPath = "assets/settings/enemy_robot_ranged.json";
    constexpr const char* kFlyingCharacterPath = "assets/settings/enemy_robot_flying.json";
    constexpr const char* kBossCharacterPath = "assets/settings/enemy_robot_boss.json";
    constexpr const char* kAnimationPath = "assets/settings/enemy_robot_animations.json";

    /// 共通設定と electricAttack・jumpKick・meleeAI を含む近戦ロボットの設定ファイルを読む。
    bool LoadCharacter(const char* path, EnemyRobotData& outData, std::string& error);
    /// 共通の鍵に加えて shooting を持つ遠距離ロボットの設定ファイルを読む。
    bool LoadRangedCharacter(EnemyRobotData& outData, EnemyRobotShootingSettings& outShooting, std::string& error, bool isFlying = false);
    /// 共通の鍵に加えて shooting・electricAttack・王の見た目と休みを持つ、王の設定ファイルを読む。
    bool LoadBossCharacter(EnemyRobotData& outData, EnemyRobotShootingSettings& outShooting, EnemyRobotBossSettings& outBoss,
        std::string& error);
    bool LoadAnimations(EnemyRobotAnimationDefinitionSet& outAnimations, std::string& error);
#if defined(_DEBUG)
    /// 元の文書の該当項目だけを書き換える。読み込みと同じ検証を通らなければ保存せず、元ファイルを保持する。
    bool SaveCharacter(const EnemyRobotData& data, std::string& error);
    bool SaveRangedCharacter(const EnemyRobotData& data, const EnemyRobotShootingSettings& shooting, std::string& error);
    /// 浮遊型。共通の鍵と shooting に加えて、浮遊の高さと傾きを書く。
    bool SaveFlyingCharacter(const EnemyRobotData& data, const EnemyRobotShootingSettings& shooting, std::string& error);
    /// 王。共通の鍵、shooting、electricAttack に加えて、被弾動作の強さ・模型の倍率・色・休みを書く。
    bool SaveBossCharacter(const EnemyRobotData& data, const EnemyRobotShootingSettings& shooting, const EnemyRobotBossSettings& boss,
        std::string& error);
    bool SaveAnimations(const EnemyRobotAnimationDefinitionSet& animations, std::string& error);
#endif
}
