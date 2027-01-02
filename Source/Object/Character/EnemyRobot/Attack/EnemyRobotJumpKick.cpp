#include "Object/Character/EnemyRobot/Attack/EnemyRobotJumpKick.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "Collision/Collider.h"
#include "Collision/CollisionSystem.h"
#include "Collision/EnvironmentSurfaceQuery.h"
#include "Collision/HitInfo.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

EnemyRobotJumpKick::EnemyRobotJumpKick(EnemyRobotBase& owner)
    : m_Owner(owner)
{
    Collider attack;
    attack.type = ColliderType::Hitbox;
    attack.shape = ColliderShape::Sphere;
    attack.IsEnabled = false;
    m_ColliderId = m_Owner.AddCollider(std::move(attack)).GetId();
}

// ===== AI から =====

bool EnemyRobotJumpKick::CanReach(const StageCollisionData& collision, const Vector3& targetPosition) const
{
    Vector3 toward = targetPosition - m_Owner.GetWorldPosition();
    // 足の高さより上下に離れた相手には当たらない。
    if (std::abs(toward.y) > m_Settings.HitHeight) return false;

    toward.y = 0.0f;
    const float distance = toward.Length();
    if (distance < m_Settings.MinRange || distance > m_Settings.MaxRange) return false;

    // 足が届く分だけは、標的の手前に降りてよい。
    const float neededDistance = distance - (m_Settings.MaxRange - m_Settings.MoveDistance);
    return FindFloorDistance(collision, toward / distance, std::min(distance, m_Settings.MoveDistance)) >= neededDistance;
}

// ===== 行動層から =====

void EnemyRobotJumpKick::TickCooldown(float deltaTime)
{
    m_CooldownRemainingSeconds = std::max(0.0f, m_CooldownRemainingSeconds - deltaTime);
}

bool EnemyRobotJumpKick::CanStart() const
{
    return m_CooldownRemainingSeconds <= 0.0f && m_Owner.GetMovement().IsGrounded();
}

void EnemyRobotJumpKick::Begin(float kickEventSeconds)
{
    m_Phase = Phase::Windup;
    m_SecondsUntilKick = kickEventSeconds;
    m_CooldownRemainingSeconds = m_Settings.CooldownSeconds;
    m_HasPlayedCounterWarning = false;
}

void EnemyRobotJumpKick::TakeOff(const std::optional<Vector3>& targetPosition)
{
    if (m_Phase != Phase::Windup) return;

    m_Phase = Phase::TakingOff;
    m_Direction = Vector3::TransformNormal(Vector3::Forward, m_Owner.GetWorldMatrix());
    m_Direction.y = 0.0f;
    m_Direction.Normalize();
    // 標的の位置を跳び越さない。
    float distance = m_Settings.MoveDistance;
    if (targetPosition)
    {
        const float targetDistance = (*targetPosition - m_Owner.GetWorldPosition()).Dot(m_Direction);
        distance = std::clamp(targetDistance, 0.0f, distance);
    }
    // 溜めの間に向きと標的が動くので、足場は踏み切る時にもう一度調べる。
    m_RemainingDistance = FindFloorDistance(CollisionSystem::GetInstance()->CollectStageCollision(), m_Direction, distance);
    // 同じ高さへ降りるまでの時間で、ちょうどその距離を進む。
    const CharacterMovementComponent::Settings& movement = m_Owner.GetMovement().GetSettings();
    const float airSeconds = 2.0f * movement.JumpVelocity / -movement.Gravity;
    m_MoveSpeed = m_RemainingDistance / airSeconds;
}

void EnemyRobotJumpKick::StartHit()
{
    if (!IsInAir()) return;

    if (Collider* attack = m_Owner.FindCollider(m_ColliderId))
    {
        attack->Attack = m_Settings.Attack;
        attack->IsEnabled = true;
        ++attack->Activation;
        m_HasHitStartedThisFrame = true;
        m_HasHit = false;
    }
}

void EnemyRobotJumpKick::EndHit()
{
    if (Collider* attack = m_Owner.FindCollider(m_ColliderId))
    {
        attack->IsEnabled = false;
    }
}

Vector3 EnemyRobotJumpKick::ConsumeMoveVelocity(float deltaTime)
{
    if (!IsInAir() || deltaTime <= 0.0f) return Vector3::Zero;

    // 残りの距離を一フレームで通り過ぎないよう、速度だけを制限する。
    const float speed = std::min(m_MoveSpeed, m_RemainingDistance / deltaTime);
    m_RemainingDistance = std::max(0.0f, m_RemainingDistance - speed * deltaTime);
    return m_Direction * speed;
}

EnemyRobotJumpKick::Step EnemyRobotJumpKick::Update(float deltaTime)
{
    const bool isGrounded = m_Owner.GetMovement().IsGrounded();
    m_SecondsUntilKick = std::max(0.0f, m_SecondsUntilKick - deltaTime);
    switch (m_Phase)
    {
    case Phase::None: return Step::Finished;
    // 地上でしか踏み切らない。浮かされたら取りやめる。
    case Phase::Windup: return isGrounded ? Step::Continue : Step::Cancelled;
    case Phase::TakingOff:
        m_Phase = Phase::Airborne;
        UpdateHitbox();
        return Step::Continue;
    case Phase::Airborne:
        UpdateHitbox();
        if (!isGrounded) return Step::Continue;

        EndHit();
        m_Phase = Phase::Recovery;
        m_RecoveryRemainingSeconds = m_Settings.RecoverySeconds;
        return Step::Landed;
    case Phase::Recovery:
        m_RecoveryRemainingSeconds = std::max(0.0f, m_RecoveryRemainingSeconds - deltaTime);
        return (m_RecoveryRemainingSeconds <= 0.0f) ? Step::Finished : Step::Continue;
    }
    return Step::Finished;
}

void EnemyRobotJumpKick::End()
{
    m_Phase = Phase::None;
    EndHit();
}

// ===== 持ち主から =====

void EnemyRobotJumpKick::UpdatePresentation()
{
    if (m_HasPlayedCounterWarning) return;

    if (const std::optional<EnemyBase::CounterWarning> warning = GetCounterWarning())
    {
        m_HasPlayedCounterWarning = true;
        EnemyRobotBase::PlayCounterWarningSound(warning->Type);
    }
}

std::optional<EnemyBase::CounterWarning> EnemyRobotJumpKick::GetCounterWarning() const
{
    const CounterWarningSettings& warning = m_Settings.CounterWarning;
    const bool isBeforeKick = (m_Phase == Phase::Windup || IsInAir()) && m_SecondsUntilKick > 0.0f;
    if (!m_Owner.IsAlive() || !isBeforeKick || m_SecondsUntilKick > warning.Seconds) return std::nullopt;

    return EnemyBase::CounterWarning{m_Owner.GetBodyCenter(), 1.0f - m_SecondsUntilKick / warning.Seconds, warning.Type};
}

bool EnemyRobotJumpKick::IsJustEvadeStart(ColliderId attackId) const
{
    return m_HasHitStartedThisFrame && attackId == m_ColliderId && m_Settings.CounterWarning.Type == CounterWarningType::JustEvade;
}

void EnemyRobotJumpKick::ResolveCollisions(std::span<const CollisionEvent> events, std::span<CollisionResponse> responses) const
{
    for (std::size_t i = 0; i < events.size(); ++i)
    {
        const CollisionEvent& event = events[i];
        if (event.OwnColliderId != m_ColliderId) continue;

        const CharacterBase* target = dynamic_cast<const CharacterBase*>(event.Other);
        if (m_HasHit || !target || !target->IsAlive() || !m_Owner.IsEnemyOf(*target))
        {
            responses[i].IsAccepted = false;
        }
    }
}

void EnemyRobotJumpKick::OnCollision(ColliderId ownColliderId, const Collider& ownCollider, const Collider& otherCollider,
    CharacterBase* target)
{
    if (ownColliderId != m_ColliderId || m_HasHit || !target) return;

    const Collider* attack = m_Owner.FindCollider(m_ColliderId);
    if (!attack || !attack->IsEnabled) return;

    // Hurt が複数あっても、一回の蹴りでプレイヤーに一度だけ当てる。
    m_HasHit = true;
    HitInfo hit = MakeHitInfo(ownCollider, otherCollider, m_Direction);
    hit.AttackerId = m_Owner.GetId();
    // 精密防御されると、この中で攻撃が中断される。
    target->TakeHit(hit);
}

// ===== 細部 =====

float EnemyRobotJumpKick::FindFloorDistance(const StageCollisionData& collision, const Vector3& direction, float distance) const
{
    // 足元からこの高さまでの差は、同じ足場とみなす。
    constexpr float kLevelTolerance = 0.5f;
    const CharacterMovementComponent& movement = m_Owner.GetMovement();
    // 縁から体がはみ出さないよう、体の半径だけ先の床まで確かめる。
    const float radius = movement.GetCapsule().Radius;
    const float stepDistance = (distance + radius) / static_cast<float>(EnvironmentSurfaceQuery::kSampleCount);
    const Vector3 position = m_Owner.GetWorldPosition();
    EnvironmentSurfaceQuery::SamplePoints points;
    Vector3 point = position;
    for (Vector3& sample : points)
    {
        // 軌道の区域では、移動側が経路に沿わせる。
        const Vector3 rail = movement.GetRailPathDirection(point, 1.0f);
        Vector3 stepDirection = direction;
        if (rail != Vector3::Zero)
        {
            stepDirection = (rail.Dot(direction) >= 0.0f) ? rail : -rail;
        }
        point += stepDirection * stepDistance;
        sample = point;
    }
    const EnvironmentSurfaceQuery::SampleHits hits = EnvironmentSurfaceQuery::CastDownSamples(collision, points,
        position.y + kLevelTolerance, position.y - kLevelTolerance);
    // 途中の切れ目も跳び越えない。踏み切った後に落とされても、縁の外へ流れないようにする。
    float floorDistance = 0.0f;
    for (const std::optional<EnvironmentSurfaceQuery::SampleHit>& hit : hits)
    {
        if (!hit || hit->Hit.Normal.y < CharacterMovementComponent::kWalkableNormalY || !m_Owner.CanStepOnto(hit->Hit.Position)) break;

        floorDistance += stepDistance;
    }
    return std::clamp(floorDistance - radius, 0.0f, distance);
}

void EnemyRobotJumpKick::UpdateHitbox()
{
    if (Collider* attack = m_Owner.FindCollider(m_ColliderId))
    {
        attack->sphere = {m_Owner.GetWorldPosition() + m_Direction * m_Settings.HitForward + Vector3::Up * m_Settings.HitHeight,
            m_Settings.HitRadius};
    }
}
