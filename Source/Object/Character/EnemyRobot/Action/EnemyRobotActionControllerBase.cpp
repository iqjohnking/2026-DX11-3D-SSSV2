#include "Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.h"

#include <algorithm>
#include <cmath>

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
    // 被弾・死亡中も重力と地形衝突は継続する。
    CharacterMovementComponent::MoveRequest request;
    request.HorizontalVelocity = velocity;
    m_Character.GetMovement().Update(m_Character.GetTransform(), collision, request, deltaTime);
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
            FaceMoveTarget(settings->TurnSpeed * deltaTime);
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
    // アニメーションが先に終わっても、後退中・撃ち上げ中には次の行動へ移らない。
    const CharacterMovementComponent& movement = m_Character.GetMovement();
    return m_IsDamageAnimationFinished && !movement.IsKnockbackActive() && movement.IsGrounded();
}

Vector3 EnemyRobotActionControllerBase::CalculateMoveVelocity(const EnemyRobotActionSettings& settings, float deltaTime)
{
    if ((!m_MoveTarget && !m_MoveDirection) || deltaTime <= 0.0f) return Vector3::Zero;

    Transform& transform = m_Character.GetTransform();
    Vector3 toward = m_MoveDirection ? *m_MoveDirection : *m_MoveTarget - transform.GetPosition();
    toward.y = 0.0f;
    const float distance = toward.Length();
    if (distance <= 1.0e-6f) return Vector3::Zero;

    if (!m_MoveDirection && m_State != State::WalkBack && distance <= settings.StopDistance + kStopDistanceTolerance) return Vector3::Zero;

    toward /= distance;
    RotateToward(toward, settings.TurnSpeed * deltaTime);
    // 停止距離を一フレームで通り過ぎないよう、速度だけを制限する。
    const float speed = settings.MaxSpeed;
    if (m_State == State::WalkBack)
    {
        return -toward * speed;
    }
    return toward * (m_MoveDirection ? speed : std::min(speed, (distance - settings.StopDistance) / deltaTime));
}

void EnemyRobotActionControllerBase::FaceMoveTarget(float maxAngle)
{
    if (!m_MoveTarget || maxAngle <= 0.0f) return;

    Vector3 toward = *m_MoveTarget - m_Character.GetTransform().GetPosition();
    toward.y = 0.0f;
    const float distance = toward.Length();
    if (distance <= 1.0e-6f) return;

    RotateToward(toward / distance, maxAngle);
}

void EnemyRobotActionControllerBase::RotateToward(const Vector3& direction, float maxAngle)
{
    Transform& transform = m_Character.GetTransform();
    Vector3 rotation = transform.GetRotation();
    const float wantedYaw = std::atan2(-direction.x, -direction.z);
    const float angle = std::remainder(wantedYaw - rotation.y, DirectX::XM_2PI);
    rotation.y += std::clamp(angle, -maxAngle, maxAngle);
    transform.SetRotation(rotation);
}
