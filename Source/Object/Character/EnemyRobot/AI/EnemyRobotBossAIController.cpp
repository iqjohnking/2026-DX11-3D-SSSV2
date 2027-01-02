#include "Object/Character/EnemyRobot/AI/EnemyRobotBossAIController.h"

#include <algorithm>

#include "Object/Character/EnemyRobot/EnemyRobotBoss.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

EnemyRobotBossAIController::EnemyRobotBossAIController(const EnemyRobotBoss& character,
    EnemyRobotActionControllerBase& action, EnemyTargetMemory& memory, const EnemyRobotShootingSettings& shooting,
    const BulletPatternSettings& pattern)
    : m_Character(character), m_Action(action), m_Memory(memory), m_ReturnHome(character, action, memory),
    m_Shots(character, action, shooting, pattern)
{
}

void EnemyRobotBossAIController::Reset()
{
    m_Shots.Reset();
    m_IsDischarging = false;
    m_RestRemaining = 0.0f;
    m_Memory.Forget();
}

// ===== 毎フレーム =====

void EnemyRobotBossAIController::Update(float deltaTime)
{
    m_RestRemaining = std::max(0.0f, m_RestRemaining - deltaTime);
    m_Action.SetMoveDirection(std::nullopt);
    m_Action.SetStrafeSpeed(std::nullopt);
    const State state = m_Action.GetState();
    // 放電を終えたか中断されたら休む。
    if (m_IsDischarging && state != State::ElectricAttack)
    {
        m_IsDischarging = false;
        StartRest();
    }
    const EnemyTargetSight sight = m_Memory.Look(m_Character);
    const bool wasShooting = m_Shots.IsShooting();
    if (m_Shots.Update(sight, deltaTime)) return;
    // 撃っている途中で中断された時も休む。
    if (wasShooting)
    {
        StartRest();
    }
    // 放電・被弾・崩れ・死亡の間は行動層に任せる。
    if (state == State::ElectricAttack || state == State::Damaged || state == State::Vulnerable || state == State::Dead) return;
    if (m_ReturnHome.Update(sight, deltaTime)) return;
    if (TryAttack(sight)) return;
    UpdateMovement();
}

// ===== 出手 =====

bool EnemyRobotBossAIController::TryAttack(const EnemyTargetSight& sight)
{
    if (!sight.IsSeen || m_RestRemaining > 0.0f) return false;

    m_Action.SetMoveTarget(sight.Position);
    // 近ければ放電、離れていれば撃つ。
    if (sight.Distance <= m_Character.GetElectricAttackSettings().TriggerRange)
    {
        if (!m_Action.TryStart(State::ElectricAttack)) return false;

        m_IsDischarging = true;
        return true;
    }
    return m_Shots.CanStart(sight) && m_Shots.TryStart(sight);
}

// ===== 走位 =====

void EnemyRobotBossAIController::UpdateMovement()
{
    // 休む間はその場で標的を向く。それ以外は停止距離まで寄る。
    // 見失っている間は最後に見た位置まで進み、着いたら残り時間はそこで待つ。
    if (m_RestRemaining > 0.0f)
    {
        m_Action.SetMoveTarget(m_Memory.GetPosition());
        m_Action.TryStart(State::Idle);
        return;
    }
    WalkTowardInArea(m_Character, m_Action, *m_Memory.GetPosition());
}

// ===== 細部 =====

void EnemyRobotBossAIController::OnWaveFired()
{
    if (m_Shots.OnWaveFired())
    {
        StartRest();
    }
}

void EnemyRobotBossAIController::StartRest()
{
    m_RestRemaining = m_Character.GetBossSettings().RestSeconds;
}
