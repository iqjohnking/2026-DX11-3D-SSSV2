#include "EnemyRobotActionController.h"

#include <algorithm>
#include <cmath>
#include "EnemyRobot.h"

using namespace DirectX::SimpleMath;
using Animation = EnemyRobotAnimationState;

// ===== 初期化 =====
EnemyRobotActionController::EnemyRobotActionController(EnemyRobot& character)
    : m_Character(character)
{
}

// ===== 外部からの要求と毎フレームの処理 =====
bool EnemyRobotActionController::TryStart(State state)
{
    if (!m_Character.IsAlive() || m_State == State::Dead || m_State == State::Shoot) return false;
    // 被弾中は硬直が解けるまで次の行動を受け付けない。
    if (m_State == State::Damaged && !CanFinishDamage()) return false;
    // 被弾と死亡は体力側の通知だけから開始する。
    if (state == State::Damaged || state == State::Dead) return false;
    if (state != m_State) ChangeState(state);
    return true;
}

void EnemyRobotActionController::Update(const StageCollisionData& collision, float deltaTime)
{
    const Vector3 velocity = UpdateState(deltaTime);
    // 被弾・死亡中も重力と地形衝突は継続する。
    m_Character.GetMovement().Update(m_Character.GetTransform(), collision, velocity, false, deltaTime);
}

// ===== 被弾・死亡・アニメーション通知 =====
void EnemyRobotActionController::OnDamaged()
{
    ChangeState(State::Damaged);
}

void EnemyRobotActionController::OnDeath()
{
    ChangeState(State::Dead);
}

void EnemyRobotActionController::OnAnimationEvent(const AnimationPlaybackEvent& event)
{
    // 中断前の通知や表示だけの終了通知で、現在の行動を変更しない。
    if (event.Kind != AnimationPlaybackEventKind::Marker || event.PlaybackId != m_ActionPlaybackId ||
        event.PlaybackId != m_Character.m_Animation.GetPlaybackId()) return;
    if (m_State == State::Damaged && event.Name == "DamageEnd")
        m_DamageAnimationFinished = true;
    else if (m_State == State::Shoot && event.Name == "ShootEnd")
        ChangeState(State::Idle);
    else if (m_State == State::Dead && event.Name == "DeathRemove")
        m_Character.FinishDeath();
}

// ===== 状態の切替 =====
void EnemyRobotActionController::ChangeState(State state)
{
    // 同じ状態への切替（連続被弾）でも終了と開始を通し、再生をやり直す。
    ExitState(m_State);
    m_State = state;
    EnterState(state);
}

void EnemyRobotActionController::EnterState(State state)
{
    EnemyRobotAnimationController& animation = m_Character.m_Animation;
    switch (state)
    {
    case State::Idle: animation.TransitionTo(Animation::Idle); break;
    case State::Walk: animation.TransitionTo(Animation::Walk); break;
    case State::WalkBack: animation.TransitionTo(Animation::WalkBack); break;
    case State::Run: animation.TransitionTo(Animation::Run); break;
    case State::Shoot: animation.TransitionTo(Animation::Shoot); break;
    case State::Damaged: animation.TransitionTo(Animation::Damage, true); break;
    case State::Dead:
        m_Character.GetMovement().StopHorizontalMovement();
        animation.TransitionTo(Animation::Death);
        break;
    }
    m_ActionPlaybackId = animation.GetPlaybackId();
}

Vector3 EnemyRobotActionController::UpdateState(float deltaTime)
{
    switch (m_State)
    {
    case State::Walk:
    case State::WalkBack:
    case State::Run:
    {
        const EnemyRobotActionSettings* settings = m_Character.m_ActionSettings.Find(m_State);
        return settings ? CalculateMoveVelocity(*settings, deltaTime) : Vector3::Zero;
    }
    case State::Damaged:
        // AI 層からの要求がなくても、硬直が解けたら待機へ戻る。
        if (CanFinishDamage()) ChangeState(State::Idle);
        return Vector3::Zero;
    // 射撃は ShootEnd、死亡は DeathRemove の通知で終わる。
    case State::Idle:
    case State::Shoot:
    case State::Dead:
    default:
        return Vector3::Zero;
    }
}

void EnemyRobotActionController::ExitState(State state)
{
    switch (state)
    {
    case State::Damaged: m_DamageAnimationFinished = false; break;
    default: break;
    }
}

bool EnemyRobotActionController::CanFinishDamage() const
{
    // アニメーションが先に終わっても、後退中・撃ち上げ中には次の行動へ移らない。
    const CharacterMovementComponent& movement = m_Character.GetMovement();
    return m_DamageAnimationFinished && !movement.IsKnockbackActive() && movement.IsGrounded();
}

// ===== 移動速度 =====
Vector3 EnemyRobotActionController::CalculateMoveVelocity(const EnemyRobotActionSettings& settings, float deltaTime)
{
    if (!m_MoveTarget || deltaTime <= 0.0f) return Vector3::Zero;
    Transform& transform = m_Character.GetTransform();
    Vector3 toward = *m_MoveTarget - transform.GetPosition();
    toward.y = 0.0f;
    const float distance = toward.Length();
    if (distance <= 1.0e-6f) return Vector3::Zero;
    if (m_State != State::WalkBack && distance <= settings.StopDistance + kStopDistanceTolerance) return Vector3::Zero;
    toward /= distance;
    Vector3 rotation = transform.GetRotation();
    const float wantedYaw = std::atan2(-toward.x, -toward.z);
    const float angle = std::remainder(wantedYaw - rotation.y, DirectX::XM_2PI);
    rotation.y += std::clamp(angle, -settings.TurnSpeed * deltaTime, settings.TurnSpeed * deltaTime);
    transform.SetRotation(rotation);
    // 停止距離を一フレームで通り過ぎないよう、速度だけを制限する。
    const float speed = settings.MaxSpeed;
    if (m_State == State::WalkBack) return -toward * speed;
    return toward * std::min(speed, (distance - settings.StopDistance) / deltaTime);
}
