#pragma once
#include "Object/Character/EnemyRobot/Action/EnemyRobotElectricActionController.h"
class EnemyRobotMelee;
/// 攻撃として放電だけを受け付け、蓄電の間は両腕の電極に火花を散らす。
class EnemyRobotMeleeActionController final : public EnemyRobotElectricActionController
{
public:
    EnemyRobotMeleeActionController(EnemyRobotMelee& character, EnemyRobotElectricAttack& electricAttack);
protected:
    void OnChargingChanged(bool isCharging) override;
private:
    EnemyRobotMelee& m_Robot;
};
