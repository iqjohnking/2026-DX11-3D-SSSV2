#pragma once
#include "Object/Character/EnemyRobot/Action/EnemyRobotElectricActionController.h"
class EnemyRobotBoss;
/// 王の行動。射撃と放電の両方を受け付け、実行は共通層に任せる。
class EnemyRobotBossActionController final : public EnemyRobotElectricActionController
{
public:
    EnemyRobotBossActionController(EnemyRobotBoss& character, EnemyRobotElectricAttack& electricAttack);
protected:
    bool CanStartAttack(State state) const override;
};
