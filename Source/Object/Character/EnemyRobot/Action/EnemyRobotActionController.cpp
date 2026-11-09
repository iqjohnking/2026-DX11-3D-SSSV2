#include "Object/Character/EnemyRobot/Action/EnemyRobotActionController.h"

#include <algorithm>
#include <cmath>

#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;
using Animation = EnemyRobotAnimationState;

// ===== 初期化 =====
EnemyRobotActionController::EnemyRobotActionController(EnemyRobotBase& character)
    : m_Character(character)
{
}

// ===== 外部からの要求と毎フレームの処理 =====
bool EnemyRobotActionController::TryStart(State state)
{
    if (!m_Character.IsAlive() || m_State == State::Dead || m_State == State::Shoot || m_State == State::ElectricAttack) return false;

    // 被弾中は硬直が解けるまで次の行動を受け付けない。
    if (m_State == State::Damaged && !CanFinishDamage()) return false;

    // 被弾と死亡は体力側の通知だけから開始する。
    if (state == State::Damaged || state == State::Dead) return false;

    if (state == State::ElectricAttack)
    {
        const EnemyRobotElectricAttackSettings& settings = m_Character.GetElectricAttackSettings();
        if (settings.TriggerRange <= 0.0f || m_ElectricRecoveryRemainingSeconds > 0.0f || !m_Character.GetMovement().IsGrounded()) return false;
    }

    if (state != m_State)
    {
        ChangeState(state);
    }
    return true;
}

std::optional<float> EnemyRobotActionController::GetElectricChargeProgress() const
{
    if (m_State != State::ElectricAttack || m_HasDischarged) return std::nullopt;

    const float chargeSeconds = m_Character.GetElectricAttackSettings().ChargeSeconds;
    return std::clamp(1.0f - m_ElectricChargeRemainingSeconds / chargeSeconds, 0.0f, 1.0f);
}

void EnemyRobotActionController::CancelElectricAttack()
{
    if (m_State == State::ElectricAttack)
    {
        ChangeState(State::Idle);
    }
}

void EnemyRobotActionController::Update(const StageCollisionData& collision, float deltaTime)
{
    // 被弾で待機姿勢が中断されても、放電後の再使用待ちは続ける。
    m_ElectricRecoveryRemainingSeconds = std::max(0.0f, m_ElectricRecoveryRemainingSeconds - deltaTime);
    const Vector3 velocity = UpdateState(deltaTime);
    // 被弾・死亡中も重力と地形衝突は継続する。
    m_Character.GetMovement().Update(m_Character.GetTransform(), collision, velocity, false, deltaTime);
    if (m_State == State::ElectricAttack)
    {
        UpdateElectricAttack(deltaTime);
    }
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
        event.PlaybackId != m_Character.GetAnimationController().GetPlaybackId()) return;
    if (m_State == State::Damaged && event.Name == "DamageEnd")
    {
        m_IsDamageAnimationFinished = true;
    }
    else if (m_State == State::Shoot && event.Name == "Shoot")
    {
        m_Character.OnShootEvent();
    }
    else if (m_State == State::Shoot && event.Name == "ShootEnd")
    {
        ChangeState(State::Idle);
    }
    else if (m_State == State::Dead && event.Name == "DeathRemove")
    {
        m_Character.FinishDeath();
    }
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
    EnemyRobotAnimationController& animation = m_Character.GetAnimationController();
    switch (state)
    {
    case State::Idle: animation.TransitionTo(Animation::Idle); break;
    case State::Walk: animation.TransitionTo(Animation::Walk); break;
    case State::WalkBack: animation.TransitionTo(Animation::WalkBack); break;
    case State::Run: animation.TransitionTo(Animation::Run); break;
    case State::Shoot: animation.TransitionTo(Animation::Shoot); break;
    case State::ElectricAttack:
        animation.TransitionTo(Animation::Idle);
        m_Character.GetMovement().StopHorizontalMovement();
        // 全周攻撃なので、充電を始めた後は標的を追って旋回しない。
        FaceMoveTarget(DirectX::XM_PI);
        m_ElectricChargeRemainingSeconds = m_Character.GetElectricAttackSettings().ChargeSeconds;
        m_HasDischarged = false;
        m_Character.OnElectricChargeStarted();
        break;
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
        const EnemyRobotActionSettings* settings = m_Character.GetActionSettings().Find(m_State);
        return settings ? CalculateMoveVelocity(*settings, deltaTime) : Vector3::Zero;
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

void EnemyRobotActionController::ExitState(State state)
{
    switch (state)
    {
    case State::ElectricAttack: m_Character.OnElectricAttackEnded(); break;
    case State::Damaged: m_IsDamageAnimationFinished = false; break;
    default: break;
    }
}

void EnemyRobotActionController::UpdateElectricAttack(float deltaTime)
{
    if (m_HasDischarged)
    {
        if (m_ElectricRecoveryRemainingSeconds <= 0.0f)
        {
            ChangeState(State::Idle);
        }
        return;
    }
    if (!m_Character.GetMovement().IsGrounded())
    {
        CancelElectricAttack();
        return;
    }
    m_ElectricChargeRemainingSeconds = std::max(0.0f, m_ElectricChargeRemainingSeconds - deltaTime);
    if (m_ElectricChargeRemainingSeconds > 0.0f) return;

    // このフレームの衝突処理が終わる前に放電を終了しない。
    m_HasDischarged = true;
    m_ElectricRecoveryRemainingSeconds = m_Character.GetElectricAttackSettings().RecoverySeconds;
    m_Character.OnElectricDischarge();
}

bool EnemyRobotActionController::CanFinishDamage() const
{
    // アニメーションが先に終わっても、後退中・撃ち上げ中には次の行動へ移らない。
    const CharacterMovementComponent& movement = m_Character.GetMovement();
    return m_IsDamageAnimationFinished && !movement.IsKnockbackActive() && movement.IsGrounded();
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
    RotateToward(toward, settings.TurnSpeed * deltaTime);
    // 停止距離を一フレームで通り過ぎないよう、速度だけを制限する。
    const float speed = settings.MaxSpeed;
    if (m_State == State::WalkBack)
    {
        return -toward * speed;
    }
    return toward * std::min(speed, (distance - settings.StopDistance) / deltaTime);
}

// ===== 向き =====
void EnemyRobotActionController::FaceMoveTarget(float maxAngle)
{
    if (!m_MoveTarget || maxAngle <= 0.0f) return;

    Vector3 toward = *m_MoveTarget - m_Character.GetTransform().GetPosition();
    toward.y = 0.0f;
    const float distance = toward.Length();
    if (distance <= 1.0e-6f) return;

    RotateToward(toward / distance, maxAngle);
}

void EnemyRobotActionController::RotateToward(const Vector3& direction, float maxAngle)
{
    Transform& transform = m_Character.GetTransform();
    Vector3 rotation = transform.GetRotation();
    const float wantedYaw = std::atan2(-direction.x, -direction.z);
    const float angle = std::remainder(wantedYaw - rotation.y, DirectX::XM_2PI);
    rotation.y += std::clamp(angle, -maxAngle, maxAngle);
    transform.SetRotation(rotation);
}
