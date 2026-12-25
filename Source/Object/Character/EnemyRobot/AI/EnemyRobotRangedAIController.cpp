#include "Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.h"

#include "Collision/CollisionSystem.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

EnemyRobotRangedAIController::EnemyRobotRangedAIController(const EnemyRobotBase& character,
    EnemyRobotActionControllerBase& action, EnemyTargetMemory& memory, const EnemyRobotShootingSettings& shooting,
    const BulletPatternSettings& pattern)
    : m_Character(character), m_Action(action), m_Shooting(shooting), m_Memory(memory), m_ReturnHome(character, action, memory),
    m_Shots(character, action, shooting, pattern), m_WalkAroundTarget(character, action)
{
}

// ===== 毎フレーム =====

void EnemyRobotRangedAIController::Update(float deltaTime)
{
    m_Action.SetMoveDirection(std::nullopt);
    m_Action.SetStrafeSpeed(std::nullopt);
    const EnemyTargetSight sight = m_Memory.Look(m_Character);
    if (m_Shots.Update(sight, deltaTime)) return;
    if (WaitForAlertSign(m_Memory, m_Action)) return;
    if (m_ReturnHome.Update(sight, deltaTime)) return;
    if (TryAttack(sight)) return;
    UpdateMovement(sight);
}

// ===== 出手 =====

bool EnemyRobotRangedAIController::TryAttack(const EnemyTargetSight& sight)
{
    if (sight.Distance < m_Shooting.RetreatDistance || !m_Shots.CanStart(sight) || !m_Character.CanTakeTurn()) return false;

    return m_Shots.TryStart(sight);
}

// ===== 走位 =====

void EnemyRobotRangedAIController::UpdateMovement(const EnemyTargetSight& sight)
{
    // 射程の外なら寄り、近すぎれば下がる。射程内は周回して順番を待つ。
    // 見失っている間は最後に見た位置まで進み、着いたら残り時間はそこで待つ。
    if (!sight.IsSeen || sight.Distance > m_Shooting.AttackRange)
    {
        WalkTowardInArea(m_Character, m_Action, *m_Memory.GetPosition());
        return;
    }
    m_Action.SetMoveTarget(sight.Position);
    if (sight.Distance >= m_Shooting.RetreatDistance)
    {
        m_WalkAroundTarget.Update(CollisionSystem::GetInstance()->CollectStageCollision(), sight);
        return;
    }
    m_Action.TryStart(CanWalkBackInArea(m_Character, sight) ? State::WalkBack : State::Idle);
}
