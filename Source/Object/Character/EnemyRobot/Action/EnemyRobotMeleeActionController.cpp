#include "Object/Character/EnemyRobot/Action/EnemyRobotMeleeActionController.h"
#include <algorithm>
#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"
using namespace DirectX::SimpleMath;
using Animation = EnemyRobotAnimationState;
EnemyRobotMeleeActionController::EnemyRobotMeleeActionController(EnemyRobotMelee& character)
    : EnemyRobotActionControllerBase(character), m_Robot(character)
{
}
std::optional<float> EnemyRobotMeleeActionController::GetElectricChargeProgress() const
{
    if (m_State != State::ElectricAttack || m_HasDischarged) return std::nullopt;

    const float chargeSeconds = m_Robot.GetElectricAttackSettings().ChargeSeconds;
    return std::clamp(1.0f - m_ElectricChargeRemainingSeconds / chargeSeconds, 0.0f, 1.0f);
}

void EnemyRobotMeleeActionController::CancelElectricAttack()
{
    if (m_State == State::ElectricAttack)
    {
        ChangeState(State::Idle);
    }
}

bool EnemyRobotMeleeActionController::CanStartAttack(State state) const
{
    if (state != State::ElectricAttack || m_ElectricRecoveryRemainingSeconds > 0.0f) return false;
    if (m_Robot.GetElectricAttackSettings().TriggerRange <= 0.0f) return false;
    return m_Robot.GetMovement().IsGrounded();
}
void EnemyRobotMeleeActionController::EnterState(State state)
{
    if (state == State::ElectricAttack)
    {
        m_Robot.GetAnimationController().TransitionTo(Animation::Idle);
        m_Robot.GetMovement().StopHorizontalMovement();
        // 全周攻撃なので、現在の向きのまま充電する。
        m_ElectricChargeRemainingSeconds = m_Robot.GetElectricAttackSettings().ChargeSeconds;
        m_HasDischarged = false;
        m_Robot.OnElectricChargeStarted();
        return;
    }
    EnemyRobotActionControllerBase::EnterState(state);
}
void EnemyRobotMeleeActionController::ExitState(State state)
{
    if (state == State::ElectricAttack)
    {
        m_Robot.OnElectricAttackEnded();
    }
    EnemyRobotActionControllerBase::ExitState(state);
}
void EnemyRobotMeleeActionController::Update(const StageCollisionData& collision, float deltaTime)
{
    m_ElectricRecoveryRemainingSeconds = std::max(0.0f, m_ElectricRecoveryRemainingSeconds - deltaTime);
    EnemyRobotActionControllerBase::Update(collision, deltaTime);
    if (m_State == State::ElectricAttack)
    {
        UpdateElectricAttack(deltaTime);
    }
}
void EnemyRobotMeleeActionController::UpdateElectricAttack(float deltaTime)
{
    if (m_HasDischarged)
    {
        if (m_ElectricRecoveryRemainingSeconds <= 0.0f)
        {
            ChangeState(State::Idle);
        }
        return;
    }
    if (!m_Character.GetMovement().IsGrounded())
    {
        CancelElectricAttack();
        return;
    }
    m_ElectricChargeRemainingSeconds = std::max(0.0f, m_ElectricChargeRemainingSeconds - deltaTime);
    if (m_ElectricChargeRemainingSeconds > 0.0f) return;

    // このフレームの衝突処理が終わる前に放電を終了しない。
    m_HasDischarged = true;
    m_ElectricRecoveryRemainingSeconds = m_Robot.GetElectricAttackSettings().RecoverySeconds;
    m_Robot.OnElectricDischarge();
}
