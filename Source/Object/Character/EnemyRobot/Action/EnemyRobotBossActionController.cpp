#include "Object/Character/EnemyRobot/Action/EnemyRobotBossActionController.h"
#include "Object/Character/EnemyRobot/EnemyRobotBoss.h"

EnemyRobotBossActionController::EnemyRobotBossActionController(EnemyRobotBoss& character, EnemyRobotElectricAttack& electricAttack)
    : EnemyRobotElectricActionController(character, electricAttack)
{
}

bool EnemyRobotBossActionController::CanStartAttack(State state) const
{
    return state == State::Shoot || EnemyRobotElectricActionController::CanStartAttack(state);
}
