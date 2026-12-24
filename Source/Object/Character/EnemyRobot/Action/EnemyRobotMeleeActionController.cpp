#include "Object/Character/EnemyRobot/Action/EnemyRobotMeleeActionController.h"
#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"

EnemyRobotMeleeActionController::EnemyRobotMeleeActionController(EnemyRobotMelee& character, EnemyRobotElectricAttack& electricAttack)
    : EnemyRobotElectricActionController(character, electricAttack), m_Robot(character)
{
}

void EnemyRobotMeleeActionController::OnChargingChanged(bool isCharging)
{
    m_Robot.SetElectricChargeArcsEnabled(isCharging);
}
