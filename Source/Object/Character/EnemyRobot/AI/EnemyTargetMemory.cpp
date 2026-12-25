#include "Object/Character/EnemyRobot/AI/EnemyTargetMemory.h"

#include <cmath>
#include <memory>

#include "Collision/CollisionSystem.h"
#include "Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 頭の高さ同士を結ぶ線が、壁や閉じた扉に遮られているか。低い遮蔽物の後ろにいても、頭が見えれば隠れていない。
    bool IsHiddenByWall(const CharacterBase& character, const CharacterBase& target)
    {
        const auto findHead = [](const CharacterBase& owner)
        {
            const BoundingCapsule& capsule = owner.GetMovement().GetCapsule();
            return (capsule.StartPoint.y > capsule.EndPoint.y) ? capsule.StartPoint : capsule.EndPoint;
        };
        float hitT = 1.0f;
        return CollisionSystem::GetInstance()->RaycastStage({findHead(character), findHead(target)}, hitT);
    }
}

std::optional<Vector3> FindEnemyTargetPosition(const EnemyRobotBase& character, EnemyTargetPoint point)
{
    const std::shared_ptr<CharacterBase> found = character.GetTarget();
    if (!found || !found->IsAlive() || !character.IsEnemyOf(*found)) return std::nullopt;
    if (point == EnemyTargetPoint::Feet) return found->GetWorldPosition();

    const BoundingCapsule& capsule = found->GetMovement().GetCapsule();
    return (capsule.StartPoint + capsule.EndPoint) * 0.5f;
}

EnemyTargetSight EnemyTargetMemory::Look(const EnemyRobotBase& character)
{
    EnemyTargetSight sight;
    sight.Position = FindEnemyTargetPosition(character, EnemyTargetPoint::Feet);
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
    const bool isInRange = walk && sight.Distance <= walk->DetectionRange;
    // 壁が邪魔をするのは気付く時だけ。気付いた後は、壁の向こうへ回られても探知距離の中なら見失わない。
    sight.IsSeen = isInRange && (m_Position || !IsHiddenByWall(character, *character.GetTarget()));
    if (sight.IsSeen)
    {
        Remember(*sight.Position, m_ChaseSeconds);
        m_HasSeenTarget = true;
    }
    return sight;
}

void EnemyTargetMemory::NoticeByHit(const EnemyRobotBase& character)
{
    if (const std::optional<Vector3> position = FindEnemyTargetPosition(character, EnemyTargetPoint::Feet))
    {
        Remember(*position, m_ChaseSeconds);
        m_HasSeenTarget = true;
    }
}

void EnemyTargetMemory::Hear(const EnemyTargetMemory& ally, float freshNewsSeconds)
{
    if (!ally.m_Position || (m_Position && m_RemainingSeconds >= ally.m_RemainingSeconds)) return;

    const float secondsSinceSeen = ally.m_ChaseSeconds - ally.m_RemainingSeconds;
    if (!m_Position && secondsSinceSeen > ally.m_AlertSeconds + freshNewsSeconds) return;

    Remember(*ally.m_Position, ally.m_RemainingSeconds);
}

void EnemyTargetMemory::Remember(const Vector3& position, float remainingSeconds)
{
    if (!m_Position)
    {
        m_AwareSeconds = 0.0f;
        m_IsNoticePending = true;
    }
    m_Position = position;
    m_RemainingSeconds = remainingSeconds;
}

bool WaitForAlertSign(const EnemyTargetMemory& memory, EnemyRobotActionControllerBase& action)
{
    if (!memory.IsAlerting()) return false;

    action.SetMoveTarget(memory.GetPosition());
    // 待機の旋回が 0 の近接型も、横歩きの指定がある間は標的を向く。
    action.SetStrafeSpeed(0.0f);
    action.TryStart(EnemyRobotActionState::Idle);
    return true;
}

void WalkTowardInArea(const EnemyRobotBase& character, EnemyRobotActionControllerBase& action, const Vector3& goal)
{
    const EnemyRobotActionSettings& walk = character.GetActionSettings().Walk;
    const Vector3 destination = character.FindNearestPointInArea(goal);
    const Vector3 offset = destination - character.GetWorldPosition();
    const bool isFar = std::hypot(offset.x, offset.z) > walk.StopDistance + EnemyRobotActionControllerBase::kStopDistanceTolerance;
    const bool canWalk = isFar && walk.MaxSpeed > 0.0f && character.CanWalkToward(destination);
    action.SetMoveTarget(canWalk ? destination : goal);
    action.TryStart(canWalk ? EnemyRobotActionState::Walk : EnemyRobotActionState::Idle);
}

bool CanWalkBackInArea(const EnemyRobotBase& character, const EnemyTargetSight& sight)
{
    return character.GetActionSettings().WalkBack.MaxSpeed > 0.0f &&
        character.CanWalkToward(character.GetWorldPosition() - sight.Direction * sight.Distance);
}
