#include "Object/Character/EnemyRobot/AI/EnemyTargetMemory.h"

#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;

std::optional<Vector3> FindEnemyTargetPosition(const EnemyRobotBase& character,
    const std::weak_ptr<CharacterBase>& target, EnemyTargetPoint point)
{
    const std::shared_ptr<CharacterBase> found = target.lock();
    if (!found || !found->IsAlive() || !character.IsEnemyOf(*found)) return std::nullopt;
    if (point == EnemyTargetPoint::Feet) return found->GetWorldPosition();

    const BoundingCapsule& capsule = found->GetMovement().GetCapsule();
    return (capsule.StartPoint + capsule.EndPoint) * 0.5f;
}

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
    // 水平に重なっている間は向きが決まらない。見えてはいる。
    if (sight.Distance > 1.0e-6f)
    {
        sight.Direction = toward / sight.Distance;
    }
    const EnemyRobotActionSettings* walk = character.GetActionSettings().Find(EnemyRobotActionState::Walk);
    sight.IsSeen = walk && sight.Distance <= walk->DetectionRange && character.CanEngage(*sight.Position);
    if (sight.IsSeen)
    {
        Remember(*sight.Position);
    }
    return sight;
}
