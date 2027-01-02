#include "Object/Character/EnemyRobot/Action/EnemyRobotActionControllerBase.h"

#include <algorithm>
#include <cmath>

#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;
using Animation = EnemyRobotAnimationState;

namespace
{
    // 終わるまで他の行動に替えない状態。
    bool IsAttack(EnemyRobotActionState state)
    {
        return state == EnemyRobotActionState::Shoot || state == EnemyRobotActionState::ElectricAttack ||
            state == EnemyRobotActionState::JumpKick;
    }
}

// ===== 準備 =====

EnemyRobotActionControllerBase::EnemyRobotActionControllerBase(EnemyRobotBase& character)
    : m_Character(character)
{
}

// ===== 毎フレーム =====

void EnemyRobotActionControllerBase::Update(const StageCollisionData& collision, float deltaTime)
{
    const Vector3 velocity = UpdateState(deltaTime);
    CharacterMovementComponent::MoveRequest request;
    // どの型も自分では区域から出ない。攻撃で飛ばされている間は、移動側がこの速度を使わない。
    request.HorizontalVelocity = m_Character.LimitVelocityToArea(velocity, deltaTime);
    request.VerticalVelocity = GetVerticalVelocity(deltaTime);
    request.IsJumpRequested = IsJumpRequested();
    m_Character.GetMovement().Update(m_Character, collision, request, deltaTime);
}

// ===== 細部 =====

bool EnemyRobotActionControllerBase::TryStart(State state)
{
    if (!m_Character.IsAlive() || m_State == State::Dead || IsAttack(m_State)) return false;

    // 被弾中は硬直が解けるまで次の行動を受け付けない。
    if (m_State == State::Damaged && !CanFinishDamage()) return false;

    // 崩れた状態は秒数が過ぎるまで終わらない。
    if (m_State == State::Vulnerable) return false;

    // 被弾と死亡は体力側の通知、崩れた状態はジャストパリィの通知だけから開始する。
    if (state == State::Damaged || state == State::Vulnerable || state == State::Dead) return false;

    if (IsAttack(state) && !CanStartAttack(state)) return false;

    if (state != m_State)
    {
        ChangeState(state);
    }
    return true;
}

void EnemyRobotActionControllerBase::OnDamaged()
{
    if (m_State == State::Vulnerable)
    {
        // 残り秒数を変えずに、被弾の動作だけをやり直す。
        EnemyRobotAnimationController& animation = m_Character.GetAnimationController();
        animation.TransitionTo(Animation::Damage, true);
        m_ActionPlaybackId = animation.GetPlaybackId();
        return;
    }
    ChangeState(State::Damaged);
}

void EnemyRobotActionControllerBase::StartVulnerable(float seconds)
{
    ChangeState(State::Vulnerable);
    m_VulnerableRemaining = seconds;
    m_HasVulnerableLanded = false;
}

void EnemyRobotActionControllerBase::OnDeath()
{
    ChangeState(State::Dead);
}

void EnemyRobotActionControllerBase::Interrupt()
{
    if (m_State == State::Idle || m_State == State::Damaged || m_State == State::Dead) return;

    m_MoveDirection.reset();
    SetMoveTarget(std::nullopt);
    m_StrafeSpeed.reset();
    ChangeState(State::Idle);
}

void EnemyRobotActionControllerBase::OnAnimationEvent(const AnimationPlaybackEvent& event)
{
    // 中断前の通知や表示だけの終了通知で、現在の行動を変更しない。
    if (event.Kind != AnimationPlaybackEventKind::Marker || event.PlaybackId != m_ActionPlaybackId ||
        event.PlaybackId != m_Character.GetAnimationController().GetPlaybackId()) return;
    if (m_State == State::Shoot && event.Name == "Shoot")
    {
        m_Character.OnShootEvent();
    }
    else if (m_State == State::Shoot && event.Name == "ShootEnd")
    {
        ChangeState(State::Idle);
    }
    else if (m_State == State::Damaged && event.Name == "DamageEnd")
    {
        m_IsDamageAnimationFinished = true;
    }
    else if (m_State == State::Dead && event.Name == "DeathRemove")
    {
        m_Character.Explode();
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
    case State::Shoot: animation.TransitionTo(Animation::Shoot); break;
    // 専用の行動層が受け持つ。
    case State::ElectricAttack:
    case State::JumpKick: break;
    case State::Damaged: animation.TransitionTo(Animation::Damage, true); break;
    // 専用の素材がないので被弾の動作を使い、終わった姿勢のまま待つ。
    case State::Vulnerable:
        m_Character.GetMovement().StopHorizontalMovement();
        animation.TransitionTo(Animation::Damage, true);
        break;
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
    case State::ElectricAttack:
    case State::JumpKick: return Vector3::Zero;
    case State::Damaged:
        // AI 層からの要求がなくても、硬直が解けたら待機へ戻る。
        if (CanFinishDamage())
        {
            ChangeState(State::Idle);
        }
        return Vector3::Zero;
    case State::Vulnerable:
    {
        // 空中で崩れた時は、着地してから数える。その後に打ち上げられても数え続け、着地するまでは終えない。
        const CharacterMovementComponent& movement = m_Character.GetMovement();
        const bool isGrounded = movement.IsGrounded() && !movement.IsForcedMoveActive();
        m_HasVulnerableLanded |= isGrounded;
        if (m_HasVulnerableLanded)
        {
            m_VulnerableRemaining -= deltaTime;
        }
        if (isGrounded && m_VulnerableRemaining <= 0.0f)
        {
            ChangeState(State::Idle);
        }
        return Vector3::Zero;
    }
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
    // 吹き飛び・打ち上げ・引き寄せが終わって、着地するまで待つ。
    const CharacterMovementComponent& movement = m_Character.GetMovement();
    return m_IsDamageAnimationFinished && !movement.IsForcedMoveActive() && movement.IsGrounded();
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

    const float stopDistance = GetStopDistance(settings);
    if (!m_MoveDirection && m_State != State::WalkBack && distance <= stopDistance + kStopDistanceTolerance) return Vector3::Zero;

    toward /= distance;
    RotateToward(toward, settings.TurnSpeed * deltaTime);
    // 停止距離を一フレームで通り過ぎないよう、速度だけを制限する。
    const float speed = LimitMoveSpeed(settings.MaxSpeed, settings);
    if (m_State == State::WalkBack)
    {
        return -toward * speed;
    }
    return toward * (m_MoveDirection ? speed : std::min(speed, (distance - stopDistance) / deltaTime));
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
