#include "Object/Character/EnemyRobot/AI/EnemyTargetMemory.h"

#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;

EnemyTargetSight EnemyTargetMemory::Look(const EnemyRobotBase& character, const std::optional<Vector3>& targetPosition)
{
    EnemyTargetSight sight;
    sight.Position = targetPosition;
    if (!sight.Position)
    {
        Forget();
        return sight;
    }
    Vector3 toward = *sight.Position - character.GetWorldPosition();
    toward.y = 0.0f;
    sight.Distance = toward.Length();
    const EnemyRobotActionSettings* walk = character.GetActionSettings().Find(EnemyRobotActionState::Walk);
    sight.IsSeen = walk && sight.Distance > 1.0e-6f && sight.Distance <= walk->DetectionRange &&
        character.CanEngage(*sight.Position);
    if (sight.IsSeen)
    {
        sight.Direction = toward / sight.Distance;
        Remember(*sight.Position);
    }
    return sight;
}
