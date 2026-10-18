#include "EnemyRobotActionController.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include "EnemyRobot.h"
#include "ObjectManager.h"

using namespace DirectX::SimpleMath;
using Animation = EnemyRobotAnimationState;

EnemyRobotActionSettings::EnemyRobotActionSettings()
    : DetectionRange(12.0f),
      StopDistance(1.3f),
      MaxSpeed(0.0f),
      TurnSpeed(5.0f)
{
}

// 各動作の調整値。共通初期値から変更する項目だけを書く。
EnemyRobotActionSettingsSet::EnemyRobotActionSettingsSet()
{
    Walk.MaxSpeed = 1.5f;
    WalkBack.MaxSpeed = 1.5f;
    Run.MaxSpeed = 3.0f;
}

// ===== 初期化 =====
EnemyRobotActionController::EnemyRobotActionController(EnemyRobot& character, std::weak_ptr<CharacterBase> target)
    : m_Character(character), m_Target(std::move(target))
{
}

// ===== 外部からの要求と毎フレームの処理 =====
bool EnemyRobotActionController::TryStart(State state)
{
    if (!m_Character.IsAlive() || m_State == State::Damaged || m_State == State::Dead || m_State == State::Shoot)
        return false;
    // 被弾と死亡は体力側の通知だけから開始する。
    if (state == State::Damaged || state == State::Dead) return false;
    if (state != m_State) ChangeState(state);
    return true;
}

void EnemyRobotActionController::Update(const StageCollisionData& collision, float deltaTime)
{
    // アニメーションが先に終わっても、後退中・撃ち上げ中には追跡へ戻さない。
    const CharacterMovementComponent& movement = m_Character.GetMovement();
    if (m_State == State::Damaged && m_DamageAnimationFinished &&
        !movement.IsKnockbackActive() && movement.IsGrounded())
        ChangeState(State::Idle);
    Vector3 velocity = Vector3::Zero;
    if (m_State != State::Dead && m_State != State::Damaged && m_State != State::Shoot)
    {
        velocity = CalculateApproachVelocity(deltaTime);
        State next = State::Idle;
        if (velocity.LengthSquared() > 0.0f)
        {
            next = State::Walk;
            if (m_State == State::Run || m_State == State::WalkBack) next = m_State;
        }
        if (m_State != next) ChangeState(next);
    }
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
    m_Character.GetMovement().StopHorizontalMovement();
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

// ===== 状態切替と追跡速度 =====
void EnemyRobotActionController::ChangeState(State state)
{
    m_State = state;
    m_DamageAnimationFinished = false;
    EnemyRobotAnimationController& animation = m_Character.m_Animation;
    switch (state)
    {
    case State::Idle: animation.TransitionTo(Animation::Idle); break;
    case State::Walk: animation.TransitionTo(Animation::Walk); break;
    case State::WalkBack: animation.TransitionTo(Animation::WalkBack); break;
    case State::Run: animation.TransitionTo(Animation::Run); break;
    case State::Shoot: animation.TransitionTo(Animation::Shoot); break;
    case State::Damaged: animation.TransitionTo(Animation::Damage, true); break;
    case State::Dead: animation.TransitionTo(Animation::Death); break;
    }
    m_ActionPlaybackId = animation.GetPlaybackId();
}

Vector3 EnemyRobotActionController::CalculateApproachVelocity(float deltaTime)
{
    const EnemyRobotActionSettingsSet& settings = m_Character.m_ActionSettings;
    // Idle 中も追跡を開始できるよう、移動の候補は Walk とする。
    const EnemyRobotActionSettings* movementSettings = &settings.Walk;
    if (m_State == State::Run) movementSettings = &settings.Run;
    else if (m_State == State::WalkBack) movementSettings = &settings.WalkBack;
    const std::shared_ptr<CharacterBase> target = m_Target.lock();
    if (!target || !target->IsAlive() || !m_Character.IsEnemyOf(*target) || deltaTime <= 0.0f)
        return Vector3::Zero;
    Transform& transform = m_Character.GetTransform();
    Vector3 toward = target->GetTransform().GetPosition() - transform.GetPosition();
    toward.y = 0.0f;
    const float distance = toward.Length();
    if (distance <= 1.0e-6f || distance > movementSettings->DetectionRange) return Vector3::Zero;
    if (m_State != State::WalkBack && distance <= movementSettings->StopDistance) return Vector3::Zero;
    toward /= distance;
    Vector3 rotation = transform.GetRotation();
    const float wantedYaw = std::atan2(-toward.x, -toward.z);
    const float angle = std::remainder(wantedYaw - rotation.y, DirectX::XM_2PI);
    rotation.y += std::clamp(angle, -movementSettings->TurnSpeed * deltaTime, movementSettings->TurnSpeed * deltaTime);
    transform.SetRotation(rotation);
    // 停止距離を一フレームで通り過ぎないよう、速度だけを制限する。
    const float speed = movementSettings->MaxSpeed;
    if (m_State == State::WalkBack) return -toward * speed;
    return toward * std::min(speed, (distance - movementSettings->StopDistance) / deltaTime);
}
