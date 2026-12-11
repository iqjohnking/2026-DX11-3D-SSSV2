#include "Object/Character/EnemyRobot/Action/EnemyRobotFlyingActionController.h"
#include <algorithm>
#include <cmath>
#include "Collision/CollisionSystem.h"
#include "Object/Character/EnemyRobot/EnemyRobotFlying.h"
using namespace DirectX::SimpleMath;
using Animation = EnemyRobotAnimationState;

// ===== 準備 =====

EnemyRobotFlyingActionController::EnemyRobotFlyingActionController(EnemyRobotFlying& character)
    : EnemyRobotActionControllerBase(character), m_Robot(character)
{
}

// ===== 細部 =====

bool EnemyRobotFlyingActionController::CanStartAttack(State state) const
{
    return state == State::Shoot;
}

void EnemyRobotFlyingActionController::EnterState(State state)
{
    if (state == State::Shoot)
    {
        m_Robot.GetAnimationController().TransitionTo(Animation::Shoot);
        return;
    }
    // 浮遊中の前後移動では足を運ぶ動作を再生しない。
    if (state == State::Walk || state == State::WalkBack || state == State::Run)
    {
        m_Robot.GetAnimationController().TransitionTo(Animation::Idle);
        return;
    }
    EnemyRobotActionControllerBase::EnterState(state);
}

void EnemyRobotFlyingActionController::OnAnimationEvent(const AnimationPlaybackEvent& event)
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

// 真下の地形から決めた高さへ上下だけで移る（空から現れた時も同じ）。真下に地形が無ければ高さを保つ。
// 死亡後は他の型と同じ重力で落ちる。
std::optional<float> EnemyRobotFlyingActionController::GetVerticalVelocity(float deltaTime) const
{
    if (!m_Robot.IsAlive()) return std::nullopt;

    const Vector3 position = m_Robot.GetWorldPosition();
    constexpr float kGroundSearchDistance = 100.0f;
    float hitT = 1.0f;
    if (deltaTime <= 0.0f ||
        !CollisionSystem::GetInstance()->RaycastStage({position, position - Vector3(0.0f, kGroundSearchDistance, 0.0f)}, hitT)) return 0.0f;

    const float ground = position.y - kGroundSearchDistance * hitT;
    const float heightDelta = ground + m_Robot.GetHoverHeight() - position.y;
    const float returnSpeed = m_Robot.m_HoverReturnSpeed;
    return std::clamp(heightDelta / deltaTime, -returnSpeed, returnSpeed);
}

bool EnemyRobotFlyingActionController::CanFinishDamage() const
{
    // 外力が切れるまで待つ。浮いているので着地は待たない。
    return m_IsDamageAnimationFinished && !m_Robot.GetMovement().IsKnockbackActive();
}

float EnemyRobotFlyingActionController::LimitMoveSpeed(float speed, const EnemyRobotActionSettings& settings) const
{
    if (!m_MoveTarget) return speed;

    // 出だしを最高速にし、目的地の手前でなめらかに減速する。止まり切れるように最低の速さを残す。
    constexpr float kMinFlightSpeed = 0.6f;
    const Vector3 offset = *m_MoveTarget - m_Robot.GetWorldPosition();
    const float remaining = std::hypot(offset.x, offset.z) - (m_MoveDirection ? 0.0f : settings.StopDistance);
    return std::min(speed, std::max(kMinFlightSpeed, remaining * m_Robot.m_FlightEaseRate));
}
