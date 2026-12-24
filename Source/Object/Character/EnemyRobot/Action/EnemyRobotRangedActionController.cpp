#include "Object/Character/EnemyRobot/Action/EnemyRobotRangedActionController.h"
#include "Object/Character/EnemyRobot/EnemyRobotRanged.h"

EnemyRobotRangedActionController::EnemyRobotRangedActionController(EnemyRobotRanged& character)
    : EnemyRobotActionControllerBase(character)
{
}

bool EnemyRobotRangedActionController::CanStartAttack(State state) const
{
    return state == State::Shoot;
}
