#include "Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.h"

#include <cmath>
#include <utility>

#include "Collision/CollisionSystem.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

EnemyRobotRangedAIController::EnemyRobotRangedAIController(const EnemyRobotBase& character,
    EnemyRobotActionControllerBase& action, EnemyTargetMemory& memory, const EnemyRobotShootingSettings& shooting,
    const BulletPatternSettings& pattern, std::weak_ptr<CharacterBase> target)
    : m_Character(character), m_Action(action), m_Shooting(shooting), m_Target(std::move(target)), m_Memory(memory),
    m_Shots(character, action, shooting, pattern), m_WalkAroundTarget(character, action)
{
}

// ===== 毎フレーム =====

void EnemyRobotRangedAIController::Update(float deltaTime)
{
    m_Action.SetMoveDirection(std::nullopt);
    m_Action.SetStrafeSpeed(std::nullopt);
    const EnemyTargetSight sight = m_Memory.Look(m_Character, FindEnemyTargetPosition(m_Character, m_Target, EnemyTargetPoint::Feet));
    if (m_Shots.Update(sight, deltaTime)) return;
    if (WaitForAlertSign(m_Memory, m_Action)) return;
    if (TryAttack(sight)) return;
    UpdateMovement(sight, deltaTime);
}

// ===== 出手 =====

bool EnemyRobotRangedAIController::TryAttack(const EnemyTargetSight& sight)
{
    if (sight.Distance < m_Shooting.RetreatDistance || !m_Shots.CanStart(sight) || !m_Character.CanTakeTurn()) return false;

    return m_Shots.TryStart(sight);
}

// ===== 走位 =====

void EnemyRobotRangedAIController::UpdateMovement(const EnemyTargetSight& sight, float deltaTime)
{
    const EnemyRobotActionSettings* walk = m_Character.GetActionSettings().Find(State::Walk);
    if (!sight.IsSeen)
    {
        // 最後に見た位置まで進み、着いたら残り時間はそこで待つ。
        const std::optional<Vector3> lastSeen = m_Memory.Chase(deltaTime);
        m_Action.SetMoveTarget(lastSeen);
        bool canWalk = false;
        if (lastSeen && walk && walk->MaxSpeed > 0.0f)
        {
            const Vector3 offset = *lastSeen - m_Character.GetWorldPosition();
            canWalk = std::hypot(offset.x, offset.z) > walk->StopDistance + EnemyRobotActionControllerBase::kStopDistanceTolerance;
        }
        m_Action.TryStart(canWalk ? State::Walk : State::Idle);
        return;
    }
    // 射程の外なら寄り、近すぎれば下がる。射程内は周回して順番を待つ。
    m_Action.SetMoveTarget(sight.Position);
    if (sight.Distance >= m_Shooting.RetreatDistance && sight.Distance <= m_Shooting.AttackRange)
    {
        m_WalkAroundTarget.Update(CollisionSystem::GetInstance()->CollectStageCollision(), sight);
        return;
    }
    const EnemyRobotActionSettingsSet& actions = m_Character.GetActionSettings();
    State next = State::Idle;
    if (sight.Distance < m_Shooting.RetreatDistance)
    {
        if (actions.WalkBack.MaxSpeed > 0.0f)
        {
            next = State::WalkBack;
        }
    }
    else if (sight.Distance > m_Shooting.AttackRange && actions.Walk.MaxSpeed > 0.0f)
    {
        next = State::Walk;
    }
    m_Action.TryStart(next);
}
