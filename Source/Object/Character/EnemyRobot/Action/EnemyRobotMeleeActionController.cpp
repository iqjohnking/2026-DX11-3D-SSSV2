#include "Object/Character/EnemyRobot/Action/EnemyRobotMeleeActionController.h"
#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"
using namespace DirectX::SimpleMath;
using Animation = EnemyRobotAnimationState;
using Step = EnemyRobotElectricAttack::Step;

// ===== 準備 =====

EnemyRobotMeleeActionController::EnemyRobotMeleeActionController(EnemyRobotMelee& character)
    : EnemyRobotActionControllerBase(character), m_Robot(character)
{
}

// ===== 毎フレーム =====

void EnemyRobotMeleeActionController::Update(const StageCollisionData& collision, float deltaTime)
{
    m_Robot.m_ElectricAttack.TickRecovery(deltaTime);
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
    return m_Robot.m_ElectricAttack.GetChargeProgress();
}

std::optional<float> EnemyRobotMeleeActionController::GetSecondsUntilDischarge() const
{
    return m_Robot.m_ElectricAttack.GetSecondsUntilDischarge();
}

bool EnemyRobotMeleeActionController::CanStartAttack(State state) const
{
    return state == State::ElectricAttack && m_Robot.m_ElectricAttack.CanStart();
}

void EnemyRobotMeleeActionController::EnterState(State state)
{
    if (state == State::ElectricAttack)
    {
        m_Robot.GetAnimationController().TransitionTo(Animation::Idle);
        m_Robot.GetMovement().StopHorizontalMovement();
        // 全周攻撃なので、現在の向きのまま充電する。
        m_Robot.m_ElectricAttack.Begin(m_Robot.GetAnimationController().GetEventSeconds(Animation::ElectricDischarge, "Discharge"));
        m_Robot.SetElectricChargeArcsEnabled(true);
        return;
    }
    EnemyRobotActionControllerBase::EnterState(state);
}

void EnemyRobotMeleeActionController::ExitState(State state)
{
    if (state == State::ElectricAttack)
    {
        m_Robot.m_ElectricAttack.End();
        m_Robot.SetElectricChargeArcsEnabled(false);
    }
    EnemyRobotActionControllerBase::ExitState(state);
}

void EnemyRobotMeleeActionController::OnAnimationEvent(const AnimationPlaybackEvent& event)
{
    EnemyRobotAnimationController& animation = m_Robot.GetAnimationController();
    const bool isDischargeAnimation = event.PlaybackId == animation.GetPlaybackId() && animation.GetState() == Animation::ElectricDischarge;
    if (m_State == State::ElectricAttack && isDischargeAnimation)
    {
        if (event.Kind == AnimationPlaybackEventKind::Marker && event.Name == "Discharge" && m_Robot.m_ElectricAttack.OnDischargeMarker())
        {
            m_Robot.SetElectricChargeArcsEnabled(false);
        }
        if (event.Kind == AnimationPlaybackEventKind::Finished)
        {
            animation.TransitionTo(Animation::Idle);
        }
    }
    EnemyRobotActionControllerBase::OnAnimationEvent(event);
}

void EnemyRobotMeleeActionController::UpdateElectricAttack(float deltaTime)
{
    const Step step = m_Robot.m_ElectricAttack.UpdateTimers(deltaTime);
    if (step == Step::Finished)
    {
        ChangeState(State::Idle);
        return;
    }
    if (step == Step::Recovering) return;

    if (!m_Character.GetMovement().IsGrounded())
    {
        CancelElectricAttack();
        return;
    }
    if (step == Step::StartDischarge)
    {
        m_Robot.GetAnimationController().TransitionTo(Animation::ElectricDischarge);
    }
}
