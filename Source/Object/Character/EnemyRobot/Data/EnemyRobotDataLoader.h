#pragma once

#include <string>
#include "Object/Character/EnemyRobot/Data/EnemyRobotData.h"
#include "Object/Character/EnemyRobot/Animation/EnemyRobotAnimationDefinition.h"

// ロボットの設定ファイルを読み込む。失敗時は false と鍵の位置を含む error を返し、出力を変更しない。
namespace EnemyRobotDataLoader
{
    constexpr const char* kCharacterPath = "assets/settings/enemy_robot.json";
    constexpr const char* kRangedCharacterPath = "assets/settings/enemy_robot_ranged.json";
    constexpr const char* kAnimationPath = "assets/animation_settings/enemy_robot_animations.json";

    // 共通の鍵に加えて electricAttack を持つ近距離ロボットの設定ファイルを読む。
    bool LoadCharacter(const char* path, EnemyRobotData& outData, std::string& error);
    // 共通の鍵に加えて shooting を持つ遠距離ロボットの設定ファイルを読む。
    bool LoadRangedCharacter(EnemyRobotData& outData, EnemyRobotShootingSettings& outShooting, std::string& error);
    bool LoadAnimations(EnemyRobotAnimationDefinitionSet& outAnimations, std::string& error);
#if defined(_DEBUG)
    // 元の文書の該当項目だけを書き換える。読み込みと同じ検証を通らなければ保存せず、元ファイルを保持する。
    bool SaveCharacter(const EnemyRobotData& data, std::string& error);
    bool SaveRangedCharacter(const EnemyRobotData& data, const EnemyRobotShootingSettings& shooting, std::string& error);
    bool SaveAnimations(const EnemyRobotAnimationDefinitionSet& animations, std::string& error);
#endif
}
