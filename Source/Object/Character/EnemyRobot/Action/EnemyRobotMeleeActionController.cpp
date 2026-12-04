#include "Object/Character/EnemyRobot/Action/EnemyRobotMeleeActionController.h"
#include <algorithm>
#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"
using namespace DirectX::SimpleMath;
using Animation = EnemyRobotAnimationState;

// ===== 準備 =====

EnemyRobotMeleeActionController::EnemyRobotMeleeActionController(EnemyRobotMelee& character)
    : EnemyRobotActionControllerBase(character), m_Robot(character)
{
}

// ===== 毎フレーム =====

void EnemyRobotMeleeActionController::Update(const StageCollisionData& collision, float deltaTime)
{
    m_ElectricRecoveryRemainingSeconds = std::max(0.0f, m_ElectricRecoveryRemainingSeconds - deltaTime);
    EnemyRobotActionControllerBase::Update(collision, deltaTime);
    if (m_State == State::ElectricAttack)
    {
        UpdateElectricAttack(deltaTime);
    }
}

// ===== 終了 =====

void EnemyRobotMeleeActionController::CancelElectricAttack()
{
    if (m_State == State::ElectricAttack)
    {
        ChangeState(State::Idle);
    }
}

// ===== 細部 =====

std::optional<float> EnemyRobotMeleeActionController::GetElectricChargeProgress() const
{
    if (m_State != State::ElectricAttack || m_HasDischarged) return std::nullopt;

    const float chargeSeconds = m_Robot.GetElectricAttackSettings().ChargeSeconds;
    return std::clamp(1.0f - m_ElectricChargeRemainingSeconds / chargeSeconds, 0.0f, 1.0f);
}

std::optional<float> EnemyRobotMeleeActionController::GetSecondsUntilDischarge() const
{
    if (m_State != State::ElectricAttack || m_HasDischarged) return std::nullopt;
    return m_DischargeRemainingSeconds;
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
        m_DischargeRemainingSeconds = m_ElectricChargeRemainingSeconds +
            m_Robot.GetAnimationController().GetEventSeconds(Animation::ElectricDischarge, "Discharge");
        m_IsDischargeAnimationStarted = false;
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

void EnemyRobotMeleeActionController::OnAnimationEvent(const AnimationPlaybackEvent& event)
{
    EnemyRobotAnimationController& animation = m_Robot.GetAnimationController();
    const bool isDischargeFinished = event.Kind == AnimationPlaybackEventKind::Finished &&
        event.PlaybackId == animation.GetPlaybackId() && animation.GetState() == Animation::ElectricDischarge;
    if (m_State == State::ElectricAttack && !m_HasDischarged &&
        event.Kind == AnimationPlaybackEventKind::Marker && event.Name == "Discharge" &&
        event.PlaybackId == animation.GetPlaybackId() && animation.GetState() == Animation::ElectricDischarge)
    {
        m_HasDischarged = true;
        m_ElectricRecoveryRemainingSeconds = m_Robot.GetElectricAttackSettings().RecoverySeconds;
        m_Robot.OnElectricDischarge();
    }
    if (m_State == State::ElectricAttack && isDischargeFinished)
    {
        animation.TransitionTo(Animation::Idle);
    }
    EnemyRobotActionControllerBase::OnAnimationEvent(event);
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
    m_DischargeRemainingSeconds = std::max(0.0f, m_DischargeRemainingSeconds - deltaTime);
    if (!m_Character.GetMovement().IsGrounded())
    {
        CancelElectricAttack();
        return;
    }
    if (m_IsDischargeAnimationStarted) return;
    m_ElectricChargeRemainingSeconds = std::max(0.0f, m_ElectricChargeRemainingSeconds - deltaTime);
    if (m_ElectricChargeRemainingSeconds > 0.0f) return;

    m_IsDischargeAnimationStarted = true;
    m_Robot.GetAnimationController().TransitionTo(Animation::ElectricDischarge);
}
