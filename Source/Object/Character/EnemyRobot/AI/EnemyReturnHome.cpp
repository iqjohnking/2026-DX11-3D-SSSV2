#include "Object/Character/EnemyRobot/AI/EnemyReturnHome.h"

#include <cmath>
#include <optional>

#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;
using State = EnemyRobotActionState;

// ===== 準備 =====

EnemyReturnHome::EnemyReturnHome(const EnemyRobotBase& character, EnemyRobotActionControllerBase& action, EnemyTargetMemory& memory)
    : m_Character(character), m_Action(action), m_Memory(memory)
{
}

// ===== 毎フレーム =====

bool EnemyReturnHome::Update(const EnemyTargetSight& sight, float deltaTime)
{
    if (sight.IsSeen || m_Memory.Chase())
    {
        m_NearestDistance = std::numeric_limits<float>::max();
        m_StuckSeconds = 0.0f;
        return false;
    }
    const std::optional<EnemyHome>& home = m_Character.GetHome();
    if (!home)
    {
        m_Action.SetMoveTarget(std::nullopt);
        m_Action.TryStart(State::Idle);
        return true;
    }
    const Vector3 position = m_Character.GetWorldPosition();
    const float distance = std::hypot(home->Position.x - position.x, home->Position.z - position.z);
    if (distance <= m_Character.GetReturnArrivalDistance() + EnemyRobotActionControllerBase::kStopDistanceTolerance)
    {
        // 着いたら元の向きに戻す。待機の旋回が 0 の近接型も、横歩きの指定がある間は向きを変える。
        m_NearestDistance = std::numeric_limits<float>::max();
        m_StuckSeconds = 0.0f;
        m_Action.SetMoveTarget(position + home->Forward);
        m_Action.SetStrafeSpeed(0.0f);
        m_Action.TryStart(State::Idle);
        return true;
    }
    if (distance <= m_NearestDistance - m_Character.GetReturnProgressDistance())
    {
        m_NearestDistance = distance;
        m_StuckSeconds = 0.0f;
    }
    else
    {
        m_StuckSeconds += deltaTime;
    }
    const bool canWalk = m_StuckSeconds < m_Character.GetReturnStuckSeconds() && m_Character.CanWalkToward(home->Position);
    m_Action.SetMoveTarget(home->Position, m_Character.GetReturnArrivalDistance());
    m_Action.TryStart(canWalk ? State::Walk : State::Idle);
    return true;
}
