#include "Object/Character/EnemyRobot/Action/EnemyRobotElectricActionController.h"
#include "Object/Character/EnemyRobot/Attack/EnemyRobotElectricAttack.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"
using Animation = EnemyRobotAnimationState;
using Step = EnemyRobotElectricAttack::Step;

// ===== 準備 =====

EnemyRobotElectricActionController::EnemyRobotElectricActionController(EnemyRobotBase& character,
    EnemyRobotElectricAttack& electricAttack)
    : EnemyRobotActionControllerBase(character), m_ElectricAttack(electricAttack)
{
}

// ===== 毎フレーム =====

void EnemyRobotElectricActionController::Update(const StageCollisionData& collision, float deltaTime)
{
    m_ElectricAttack.TickRecovery(deltaTime);
    EnemyRobotActionControllerBase::Update(collision, deltaTime);
    if (m_State == State::ElectricAttack)
    {
        UpdateElectricAttack(deltaTime);
    }
}

// ===== 終了 =====

void EnemyRobotElectricActionController::CancelElectricAttack()
{
    if (m_State == State::ElectricAttack)
    {
        ChangeState(State::Idle);
    }
}

// ===== 細部 =====

bool EnemyRobotElectricActionController::CanStartAttack(State state) const
{
    return state == State::ElectricAttack && m_ElectricAttack.CanStart();
}

void EnemyRobotElectricActionController::EnterState(State state)
{
    if (state == State::ElectricAttack)
    {
        EnemyRobotAnimationController& animation = m_Character.GetAnimationController();
        animation.TransitionTo(Animation::Idle);
        m_Character.GetMovement().StopHorizontalMovement();
        // 全周攻撃なので、現在の向きのまま充電する。
        m_ElectricAttack.Begin(animation.GetEventSeconds(Animation::ElectricDischarge, "Discharge"));
        OnChargingChanged(true);
        return;
    }
    EnemyRobotActionControllerBase::EnterState(state);
}

void EnemyRobotElectricActionController::ExitState(State state)
{
    if (state == State::ElectricAttack)
    {
        m_ElectricAttack.End();
        OnChargingChanged(false);
    }
    EnemyRobotActionControllerBase::ExitState(state);
}

void EnemyRobotElectricActionController::OnAnimationEvent(const AnimationPlaybackEvent& event)
{
    EnemyRobotAnimationController& animation = m_Character.GetAnimationController();
    const bool isDischargeAnimation = event.PlaybackId == animation.GetPlaybackId() && animation.GetState() == Animation::ElectricDischarge;
    if (m_State == State::ElectricAttack && isDischargeAnimation)
    {
        if (event.Kind == AnimationPlaybackEventKind::Marker && event.Name == "Discharge" && m_ElectricAttack.OnDischargeMarker())
        {
            OnChargingChanged(false);
        }
        if (event.Kind == AnimationPlaybackEventKind::Finished)
        {
            animation.TransitionTo(Animation::Idle);
        }
    }
    EnemyRobotActionControllerBase::OnAnimationEvent(event);
}

void EnemyRobotElectricActionController::UpdateElectricAttack(float deltaTime)
{
    const Step step = m_ElectricAttack.UpdateTimers(deltaTime);
    if (step == Step::Finished)
    {
        ChangeState(State::Idle);
        return;
    }
    if (step == Step::Recovering) return;

    // 地上でしか放電しない。浮かされたら取りやめる。
    if (!m_Character.GetMovement().IsGrounded())
    {
        CancelElectricAttack();
        return;
    }
    if (step == Step::StartDischarge)
    {
        m_Character.GetAnimationController().TransitionTo(Animation::ElectricDischarge);
    }
}
