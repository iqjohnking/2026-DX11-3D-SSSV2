#include "Object/Character/EnemyRobot/Action/EnemyRobotRangedActionController.h"
#include <algorithm>
#include "Object/Character/EnemyRobot/EnemyRobotRanged.h"
using namespace DirectX::SimpleMath;
using Animation = EnemyRobotAnimationState;
EnemyRobotRangedActionController::EnemyRobotRangedActionController(EnemyRobotRanged& character)
    : EnemyRobotActionControllerBase(character), m_Robot(character)
{
}
bool EnemyRobotRangedActionController::CanStartAttack(State state) const
{
    return state == State::Shoot;
}
void EnemyRobotRangedActionController::EnterState(State state)
{
    if (state == State::Shoot)
    {
        m_Robot.GetAnimationController().TransitionTo(Animation::Shoot);
        return;
    }
    // 浮遊中の前後移動では足を運ぶ動作を再生しない。
    if (m_Robot.IsFlying() && (state == State::Walk || state == State::WalkBack || state == State::Run))
    {
        m_Robot.GetAnimationController().TransitionTo(Animation::Idle);
        return;
    }
    EnemyRobotActionControllerBase::EnterState(state);
}
void EnemyRobotRangedActionController::ExitState(State state)
{
    EnemyRobotActionControllerBase::ExitState(state);
}
void EnemyRobotRangedActionController::OnAnimationEvent(const AnimationPlaybackEvent& event)
{
    if (event.Kind == AnimationPlaybackEventKind::Marker && event.PlaybackId == m_ActionPlaybackId && event.PlaybackId == m_Robot.GetAnimationController().GetPlaybackId() && m_State == State::Shoot)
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
    EnemyRobotActionControllerBase::OnAnimationEvent(event);
}
