#include "Object/Character/EnemyRobot/Action/EnemyRobotBossActionController.h"
#include "Object/Character/EnemyRobot/EnemyRobotBoss.h"
using namespace DirectX::SimpleMath;
using Animation = EnemyRobotAnimationState;
using Step = EnemyRobotElectricAttack::Step;

// ===== 準備 =====

EnemyRobotBossActionController::EnemyRobotBossActionController(EnemyRobotBoss& character)
    : EnemyRobotActionControllerBase(character), m_Robot(character)
{
}

// ===== 毎フレーム =====

void EnemyRobotBossActionController::Update(const StageCollisionData& collision, float deltaTime)
{
    m_Robot.m_ElectricAttack.TickRecovery(deltaTime);
    EnemyRobotActionControllerBase::Update(collision, deltaTime);
    if (m_State == State::ElectricAttack)
    {
        UpdateElectricAttack(deltaTime);
    }
}

// ===== 細部 =====

bool EnemyRobotBossActionController::CanStartAttack(State state) const
{
    if (state == State::Shoot) return true;
    return state == State::ElectricAttack && m_Robot.m_ElectricAttack.CanStart();
}

void EnemyRobotBossActionController::EnterState(State state)
{
    EnemyRobotAnimationController& animation = m_Robot.GetAnimationController();
    if (state == State::Shoot)
    {
        animation.TransitionTo(Animation::Shoot);
        return;
    }
    if (state == State::ElectricAttack)
    {
        animation.TransitionTo(Animation::Idle);
        m_Robot.GetMovement().StopHorizontalMovement();
        // 全周攻撃なので、現在の向きのまま充電する。
        m_Robot.m_ElectricAttack.Begin(animation.GetEventSeconds(Animation::ElectricDischarge, "Discharge"));
        return;
    }
    EnemyRobotActionControllerBase::EnterState(state);
}

void EnemyRobotBossActionController::ExitState(State state)
{
    if (state == State::ElectricAttack)
    {
        m_Robot.m_ElectricAttack.End();
    }
    EnemyRobotActionControllerBase::ExitState(state);
}

void EnemyRobotBossActionController::OnAnimationEvent(const AnimationPlaybackEvent& event)
{
    EnemyRobotAnimationController& animation = m_Robot.GetAnimationController();
    const bool isCurrentPlayback = event.PlaybackId == animation.GetPlaybackId();
    if (m_State == State::Shoot && event.Kind == AnimationPlaybackEventKind::Marker && isCurrentPlayback &&
        event.PlaybackId == m_ActionPlaybackId)
    {
        if (event.Name == "Shoot")
        {
            m_Robot.OnShootEvent();
        }
        else if (event.Name == "ShootEnd")
        {
            ChangeState(State::Idle);
        }
    }
    if (m_State == State::ElectricAttack && isCurrentPlayback && animation.GetState() == Animation::ElectricDischarge)
    {
        if (event.Kind == AnimationPlaybackEventKind::Marker && event.Name == "Discharge")
        {
            m_Robot.m_ElectricAttack.OnDischargeMarker();
        }
        if (event.Kind == AnimationPlaybackEventKind::Finished)
        {
            animation.TransitionTo(Animation::Idle);
        }
    }
    EnemyRobotActionControllerBase::OnAnimationEvent(event);
}

void EnemyRobotBossActionController::UpdateElectricAttack(float deltaTime)
{
    const Step step = m_Robot.m_ElectricAttack.UpdateTimers(deltaTime);
    if (step == Step::Finished)
    {
        ChangeState(State::Idle);
        return;
    }
    if (step == Step::Recovering) return;

    // 地上でしか放電しない。浮かされたら取りやめる。
    if (!m_Character.GetMovement().IsGrounded())
    {
        ChangeState(State::Idle);
        return;
    }
    if (step == Step::StartDischarge)
    {
        m_Robot.GetAnimationController().TransitionTo(Animation::ElectricDischarge);
    }
}
