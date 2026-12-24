#pragma once
#include "Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.h"
class EnemyRobotRanged;
/// 攻撃として射撃だけを受け付ける。射撃・移動・被弾・死亡の実行は共通層に任せる。
class EnemyRobotRangedActionController final : public EnemyRobotActionControllerBase
{
public:
    explicit EnemyRobotRangedActionController(EnemyRobotRanged& character);
protected:
    bool CanStartAttack(State state) const override;
};
