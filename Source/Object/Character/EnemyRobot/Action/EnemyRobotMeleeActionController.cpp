#include "Object/Character/EnemyRobot/Action/EnemyRobotMeleeActionController.h"
#include "Object/Character/EnemyRobot/Attack/EnemyRobotJumpKick.h"
#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"
using namespace DirectX::SimpleMath;
using Animation = EnemyRobotAnimationState;
using Step = EnemyRobotJumpKick::Step;

// ===== 準備 =====

EnemyRobotMeleeActionController::EnemyRobotMeleeActionController(EnemyRobotMelee& character, EnemyRobotElectricAttack& electricAttack,
    EnemyRobotJumpKick& jumpKick)
    : EnemyRobotElectricActionController(character, electricAttack), m_Robot(character), m_JumpKick(jumpKick)
{
}

// ===== 毎フレーム =====

void EnemyRobotMeleeActionController::Update(const StageCollisionData& collision, float deltaTime)
{
    m_JumpKick.TickCooldown(deltaTime);
    EnemyRobotElectricActionController::Update(collision, deltaTime);
    if (m_State == State::JumpKick)
    {
        UpdateJumpKick(deltaTime);
    }
}

// ===== 終了 =====

void EnemyRobotMeleeActionController::CancelJumpKick()
{
    if (m_State == State::JumpKick)
    {
        ChangeState(State::Idle);
    }
}

// ===== 細部 =====

bool EnemyRobotMeleeActionController::CanStartAttack(State state) const
{
    if (state == State::JumpKick) return m_JumpKick.CanStart();
    return EnemyRobotElectricActionController::CanStartAttack(state);
}

void EnemyRobotMeleeActionController::EnterState(State state)
{
    if (state == State::JumpKick)
    {
        EnemyRobotAnimationController& animation = m_Character.GetAnimationController();
        animation.TransitionTo(Animation::JumpKick, true);
        m_Character.GetMovement().StopHorizontalMovement();
        m_JumpKick.Begin(animation.GetEventSeconds(Animation::JumpKick, "KickStart"));
        return;
    }
    EnemyRobotElectricActionController::EnterState(state);
}

Vector3 EnemyRobotMeleeActionController::UpdateState(float deltaTime)
{
    if (m_State != State::JumpKick) return EnemyRobotElectricActionController::UpdateState(deltaTime);

    if (m_JumpKick.CanTurn())
    {
        FaceMoveTarget(m_Character.GetActionSettings().Walk.TurnSpeed * deltaTime);
    }
    return m_JumpKick.ConsumeMoveVelocity(deltaTime);
}

void EnemyRobotMeleeActionController::ExitState(State state)
{
    if (state == State::JumpKick)
    {
        m_JumpKick.End();
    }
    EnemyRobotElectricActionController::ExitState(state);
}

bool EnemyRobotMeleeActionController::IsJumpRequested() const
{
    return m_State == State::JumpKick && m_JumpKick.IsJumpRequested();
}

void EnemyRobotMeleeActionController::OnAnimationEvent(const AnimationPlaybackEvent& event)
{
    EnemyRobotAnimationController& animation = m_Character.GetAnimationController();
    if (m_State == State::JumpKick && event.PlaybackId == animation.GetPlaybackId())
    {
        if (event.Kind == AnimationPlaybackEventKind::Marker && event.Name == "Takeoff")
        {
            m_JumpKick.TakeOff(m_MoveTarget);
        }
        else if (event.Kind == AnimationPlaybackEventKind::Marker && event.Name == "KickStart")
        {
            m_JumpKick.StartHit();
        }
        else if (event.Kind == AnimationPlaybackEventKind::Marker && event.Name == "KickEnd")
        {
            m_JumpKick.EndHit();
        }
        // 蹴りの動作は最後の姿勢のまま着地を待つ。着地の動作だけ、終わったら待機へ戻す。
        else if (event.Kind == AnimationPlaybackEventKind::Finished && animation.GetState() == Animation::JumpKickLand)
        {
            animation.TransitionTo(Animation::Idle);
        }
    }
    EnemyRobotElectricActionController::OnAnimationEvent(event);
}

void EnemyRobotMeleeActionController::OnChargingChanged(bool isCharging)
{
    m_Robot.SetElectricChargeArcsEnabled(isCharging);
}

void EnemyRobotMeleeActionController::UpdateJumpKick(float deltaTime)
{
    switch (m_JumpKick.Update(deltaTime))
    {
    case Step::Continue: break;
    case Step::Landed: m_Character.GetAnimationController().TransitionTo(Animation::JumpKickLand, true); break;
    case Step::Cancelled:
    case Step::Finished: ChangeState(State::Idle); break;
    }
}
