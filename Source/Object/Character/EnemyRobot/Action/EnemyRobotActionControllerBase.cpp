#include "Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.h"

#include <algorithm>
#include <cmath>

#include "Collision/CollisionSystem.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;
using Animation = EnemyRobotAnimationState;

// ===== 初期化 =====

// ===== 準備 =====

EnemyRobotActionControllerBase::EnemyRobotActionControllerBase(EnemyRobotBase& character)
    : m_Character(character)
{
}

// ===== 毎フレーム =====

void EnemyRobotActionControllerBase::Update(const StageCollisionData& collision, float deltaTime)
{
    const Vector3 velocity = UpdateState(deltaTime);
    // 浮遊型は真下の地形から決めた高さへ上下だけで移る（空から現れた時も同じ）。真下に地形が無ければ高さを保つ。
    // 死亡後は他の型と同じ重力で落ちる。
    CharacterMovementComponent::MoveRequest request;
    request.HorizontalVelocity = velocity;
    if (m_Character.IsFlying() && m_Character.IsAlive())
    {
        request.VerticalVelocity = 0.0f;
        const Vector3 position = m_Character.GetWorldPosition();
        constexpr float kGroundSearchDistance = 100.0f;
        float hitT = 1.0f;
        if (deltaTime > 0.0f &&
            CollisionSystem::GetInstance()->RaycastStage({position, position - Vector3(0.0f, kGroundSearchDistance, 0.0f)}, hitT))
        {
            const float ground = position.y - kGroundSearchDistance * hitT;
            const float heightDelta = ground + m_Character.m_HoverHeight - position.y;
            const float returnSpeed = m_Character.m_HoverReturnSpeed;
            request.VerticalVelocity = std::clamp(heightDelta / deltaTime, -returnSpeed, returnSpeed);
        }
    }
    m_Character.GetMovement().Update(m_Character, collision, request, deltaTime);
}

// ===== 細部 =====

bool EnemyRobotActionControllerBase::TryStart(State state)
{
    if (!m_Character.IsAlive() || m_State == State::Dead || m_State == State::Shoot || m_State == State::ElectricAttack) return false;

    // 被弾中は硬直が解けるまで次の行動を受け付けない。
    if (m_State == State::Damaged && !CanFinishDamage()) return false;

    // 被弾と死亡は体力側の通知だけから開始する。
    if (state == State::Damaged || state == State::Dead) return false;

    if ((state == State::Shoot || state == State::ElectricAttack) && !CanStartAttack(state)) return false;

    if (state != m_State)
    {
        ChangeState(state);
    }
    return true;
}

void EnemyRobotActionControllerBase::OnDamaged()
{
    ChangeState(State::Damaged);
}

void EnemyRobotActionControllerBase::OnDeath()
{
    ChangeState(State::Dead);
}

void EnemyRobotActionControllerBase::Interrupt()
{
    if (m_State == State::Idle || m_State == State::Damaged || m_State == State::Dead) return;

    m_MoveDirection.reset();
    m_MoveTarget.reset();
    m_StrafeSpeed.reset();
    ChangeState(State::Idle);
}

void EnemyRobotActionControllerBase::OnAnimationEvent(const AnimationPlaybackEvent& event)
{
    // 中断前の通知や表示だけの終了通知で、現在の行動を変更しない。
    if (event.Kind != AnimationPlaybackEventKind::Marker || event.PlaybackId != m_ActionPlaybackId ||
        event.PlaybackId != m_Character.GetAnimationController().GetPlaybackId()) return;
    if (m_State == State::Damaged && event.Name == "DamageEnd")
    {
        m_IsDamageAnimationFinished = true;
    }
    else if (m_State == State::Dead && event.Name == "DeathRemove")
    {
        m_Character.FinishDeath();
    }
}

void EnemyRobotActionControllerBase::ChangeState(State state)
{
    // 同じ状態への切替（連続被弾）でも終了と開始を通し、再生をやり直す。
    ExitState(m_State);
    m_State = state;
    EnterState(state);
    m_ActionPlaybackId = m_Character.GetAnimationController().GetPlaybackId();
}

void EnemyRobotActionControllerBase::EnterState(State state)
{
    EnemyRobotAnimationController& animation = m_Character.GetAnimationController();
    switch (state)
    {
    case State::Idle: animation.TransitionTo(Animation::Idle); break;
    case State::Walk: animation.TransitionTo(Animation::Walk); break;
    case State::WalkBack: animation.TransitionTo(Animation::WalkBack); break;
    case State::Run: animation.TransitionTo(Animation::Run); break;
    case State::Shoot:
    case State::ElectricAttack: break;
    case State::Damaged: animation.TransitionTo(Animation::Damage, true); break;
    case State::Dead:
        m_Character.GetMovement().StopHorizontalMovement();
        animation.TransitionTo(Animation::Death);
        break;
    }
}

Vector3 EnemyRobotActionControllerBase::UpdateState(float deltaTime)
{
    switch (m_State)
    {
    case State::Walk:
    case State::WalkBack:
    case State::Run:
    {
        const EnemyRobotActionSettings* settings = m_Character.GetActionSettings().Find(m_State);
        if (settings)
        {
            return CalculateMoveVelocity(*settings, deltaTime);
        }
        return Vector3::Zero;
    }
    case State::Idle:
    case State::Shoot:
    {
        // その場で標的へ向く。旋回速度 0 の設定では向きを変えない。射撃は ShootEnd の通知で終わる。
        if (const EnemyRobotActionSettings* settings = m_Character.GetActionSettings().Find(m_State))
        {
            float turnSpeed = settings->TurnSpeed;
            // 待機中の旋回が 0 の型も、順番待ちでは標的を向き続ける。
            if (m_State == State::Idle && m_StrafeSpeed)
            {
                turnSpeed = m_Character.GetActionSettings().Walk.TurnSpeed;
            }
            FaceMoveTarget(turnSpeed * deltaTime);
        }
        return Vector3::Zero;
    }
    case State::ElectricAttack: return Vector3::Zero;
    case State::Damaged:
        // AI 層からの要求がなくても、硬直が解けたら待機へ戻る。
        if (CanFinishDamage())
        {
            ChangeState(State::Idle);
        }
        return Vector3::Zero;
    // 死亡は DeathRemove の通知で終わる。
    case State::Dead:
    default:
        return Vector3::Zero;
    }
}

void EnemyRobotActionControllerBase::ExitState(State state)
{
    switch (state)
    {
    case State::Damaged: m_IsDamageAnimationFinished = false; break;
    default: break;
    }
}

bool EnemyRobotActionControllerBase::CanFinishDamage() const
{
    // 外力が切れるまで待つ。地上型は着地も待つ。
    const CharacterMovementComponent& movement = m_Character.GetMovement();
    return m_IsDamageAnimationFinished && !movement.IsKnockbackActive() &&
        (m_Character.IsFlying() || movement.IsGrounded());
}

Vector3 EnemyRobotActionControllerBase::CalculateMoveVelocity(const EnemyRobotActionSettings& settings, float deltaTime)
{
    if ((!m_MoveTarget && !m_MoveDirection) || deltaTime <= 0.0f) return Vector3::Zero;

    if (m_StrafeSpeed && m_MoveDirection)
    {
        FaceMoveTarget(settings.TurnSpeed * deltaTime);
        return *m_MoveDirection * *m_StrafeSpeed;
    }

    Vector3 toward = m_MoveDirection ? *m_MoveDirection : *m_MoveTarget - m_Character.GetWorldPosition();
    toward.y = 0.0f;
    const float distance = toward.Length();
    if (distance <= 1.0e-6f) return Vector3::Zero;

    if (!m_MoveDirection && m_State != State::WalkBack && distance <= settings.StopDistance + kStopDistanceTolerance) return Vector3::Zero;

    toward /= distance;
    RotateToward(toward, settings.TurnSpeed * deltaTime);
    // 停止距離を一フレームで通り過ぎないよう、速度だけを制限する。
    float speed = settings.MaxSpeed;
    // 浮遊型は出だしを最高速にし、目的地の手前でなめらかに減速する。
    if (m_Character.IsFlying() && m_MoveTarget)
    {
        // 止まり切れるように残す最低の速さ。
        constexpr float kMinFlightSpeed = 0.6f;
        const Vector3 offset = *m_MoveTarget - m_Character.GetWorldPosition();
        const float remaining = std::hypot(offset.x, offset.z) - (m_MoveDirection ? 0.0f : settings.StopDistance);
        speed = std::min(speed, std::max(kMinFlightSpeed, remaining * m_Character.m_FlightEaseRate));
    }
    if (m_State == State::WalkBack)
    {
        return -toward * speed;
    }
    return toward * (m_MoveDirection ? speed : std::min(speed, (distance - settings.StopDistance) / deltaTime));
}

void EnemyRobotActionControllerBase::FaceMoveTarget(float maxAngle)
{
    if (!m_MoveTarget || maxAngle <= 0.0f) return;

    Vector3 toward = *m_MoveTarget - m_Character.GetWorldPosition();
    toward.y = 0.0f;
    const float distance = toward.Length();
    if (distance <= 1.0e-6f) return;

    RotateToward(toward / distance, maxAngle);
}

void EnemyRobotActionControllerBase::RotateToward(const Vector3& direction, float maxAngle)
{
    Vector3 rotation = m_Character.GetWorldRotation();
    const float wantedYaw = std::atan2(-direction.x, -direction.z);
    const float angle = std::remainder(wantedYaw - rotation.y, DirectX::XM_2PI);
    rotation.y += std::clamp(angle, -maxAngle, maxAngle);
    m_Character.SetWorldRotation(rotation);
}
