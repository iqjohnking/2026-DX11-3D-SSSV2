#include "Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Collision/CollisionSystem.h"
#include "Collision/EnvironmentSurfaceQuery.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"
#include "Object/Bullet/Definition/BulletPatternSettings.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

EnemyRobotRangedAIController::EnemyRobotRangedAIController(const EnemyRobotBase& character,
    EnemyRobotActionControllerBase& action, const EnemyRobotShootingSettings& shooting, const BulletPatternSettings& pattern,
    std::weak_ptr<CharacterBase> target)
    : m_Character(character), m_Action(action), m_Shooting(shooting), m_Pattern(pattern), m_Target(std::move(target))
{
}

// ===== 毎フレーム =====

void EnemyRobotRangedAIController::Update(float deltaTime)
{
    m_CooldownRemaining = std::max(0.0f, m_CooldownRemaining - deltaTime);
    m_Action.SetMoveDirection(std::nullopt);
    m_Action.SetStrafeSpeed(std::nullopt);
    const EnemyTargetSight sight = UpdatePerception();
    if (UpdateOngoingAttack(sight, deltaTime)) return;
    if (TryAttack(sight)) return;
    UpdateMovement(sight, deltaTime);
}

// ===== 感知 =====

// 標的を見つける距離は Walk の detectionRange を使う。
EnemyTargetSight EnemyRobotRangedAIController::UpdatePerception()
{
    EnemyTargetSight sight;
    sight.Position = FindTargetPosition();
    if (!sight.Position)
    {
        m_Memory.Forget();
        return sight;
    }
    Vector3 toward = *sight.Position - m_Character.GetWorldPosition();
    toward.y = 0.0f;
    sight.Distance = toward.Length();
    const EnemyRobotActionSettings* walk = m_Character.GetActionSettings().Find(State::Walk);
    sight.IsSeen = walk && sight.Distance > 1.0e-6f && sight.Distance <= walk->DetectionRange &&
        m_Character.CanEngage(*sight.Position);
    if (sight.IsSeen)
    {
        sight.Direction = toward / sight.Distance;
        m_Memory.Remember(*sight.Position);
    }
    return sight;
}

// ===== 出手中 =====

bool EnemyRobotRangedAIController::UpdateOngoingAttack(const EnemyTargetSight& sight, float deltaTime)
{
    if (m_WavesRemaining <= 0) return false;

    // 被弾・死亡で射撃動作が中断されたか標的を失ったら、残りの波は撃たない。
    const State state = m_Action.GetState();
    if (!sight.IsSeen || state == State::Damaged || state == State::Dead)
    {
        EndPattern();
        return false;
    }
    // 射撃中の要求は行動層が拒否する。ShootEnd で待機へ戻った同じフレームに次の波の動作を始める。
    m_Action.SetMoveTarget(m_IsDirectionLocked ? std::nullopt : sight.Position);
    m_Action.TryStart(State::Shoot);
    if (m_Pattern.IntervalMaxSeconds > 0.0f)
    {
        m_SecondsUntilNextShot -= deltaTime;
        if (m_SecondsUntilNextShot <= 0.0f)
        {
            m_IsShotDue = true;
            m_SecondsUntilNextShot = PickInterval();
        }
    }
    return true;
}

// ===== 出手 =====

bool EnemyRobotRangedAIController::TryAttack(const EnemyTargetSight& sight)
{
    if (!sight.IsSeen || m_CooldownRemaining > 0.0f || sight.Distance < m_Shooting.RetreatDistance ||
        sight.Distance > m_Shooting.AttackRange || !IsAimed(sight.Direction) ||
        !m_Character.CanTakeTurn()) return false;

    // 射撃中も向きは標的を追う。被弾中などの要求は行動層が拒否する。
    m_Action.SetMoveTarget(sight.Position);
    if (!m_Action.TryStart(State::Shoot)) return false;

    m_WavesRemaining = m_Pattern.Waves;
    m_IsDirectionLocked = false;
    m_SecondsUntilNextShot = PickInterval();
    return true;
}

// ===== 走位 =====

void EnemyRobotRangedAIController::UpdateMovement(const EnemyTargetSight& sight, float deltaTime)
{
    const EnemyRobotActionSettings* walk = m_Character.GetActionSettings().Find(State::Walk);
    if (!sight.IsSeen)
    {
        // 最後に見た位置まで進み、着いたら残り時間はそこで待つ。
        const std::optional<Vector3> lastSeen = m_Memory.Chase(deltaTime);
        m_Action.SetMoveTarget(lastSeen);
        bool canWalk = false;
        if (lastSeen && walk && walk->MaxSpeed > 0.0f)
        {
            const Vector3 offset = *lastSeen - m_Character.GetWorldPosition();
            canWalk = std::hypot(offset.x, offset.z) > walk->StopDistance + EnemyRobotActionControllerBase::kStopDistanceTolerance;
        }
        m_Action.TryStart(canWalk ? State::Walk : State::Idle);
        return;
    }
    // 射程の外なら寄り、近すぎれば下がる。射程内は周回して順番を待つ。
    m_Action.SetMoveTarget(sight.Position);
    if (sight.Distance >= m_Shooting.RetreatDistance && sight.Distance <= m_Shooting.AttackRange)
    {
        UpdateOrbit(sight);
        return;
    }
    const EnemyRobotActionSettingsSet& actions = m_Character.GetActionSettings();
    State next = State::Idle;
    if (sight.Distance < m_Shooting.RetreatDistance)
    {
        if (actions.WalkBack.MaxSpeed > 0.0f)
        {
            next = State::WalkBack;
        }
    }
    else if (sight.Distance > m_Shooting.AttackRange && actions.Walk.MaxSpeed > 0.0f)
    {
        next = State::Walk;
    }
    m_Action.TryStart(next);
}

void EnemyRobotRangedAIController::UpdateOrbit(const EnemyTargetSight& sight)
{
    const EnemyRobotWaitingSettings& waiting = m_Character.GetWaitingSettings();
    m_Action.SetStrafeSpeed(waiting.OrbitSpeed);
    // 軌道の区域は回れないので、その場で標的を向いて待つ。
    if (m_Character.GetMovement().GetAreaMovementSettings().RailPathPoints.empty())
    {
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            // 円の接線に、半径へ戻す分を足した向き。
            Vector3 direction = Vector3::Up.Cross(-sight.Direction) * m_OrbitSign +
                sight.Direction * std::clamp(sight.Distance - waiting.OrbitRadius, -1.0f, 1.0f);
            direction.Normalize();
            if (CanStep(direction))
            {
                m_Action.SetMoveDirection(direction);
                m_Action.TryStart(State::Walk);
                return;
            }
            // 壁や崖に当たる向きは反転する。
            m_OrbitSign = -m_OrbitSign;
        }
    }
    m_Action.TryStart(State::Idle);
}

bool EnemyRobotRangedAIController::CanStep(const Vector3& direction) const
{
    constexpr float kProbeDistance = 0.6f;
    constexpr float kGroundProbeHeight = 0.5f;
    constexpr float kMaxDropHeight = 0.5f;
    const StageCollisionData& collision = CollisionSystem::GetInstance()->CollectStageCollision();
    const Vector3 displacement = direction * kProbeDistance;
    const Vector3 allowed = m_Character.GetMovement().ConstrainBodyPush(m_Character.GetWorldTransform(), collision, displacement);
    // 壁で削られた向きへは進まない。
    if (std::hypot(allowed.x - displacement.x, allowed.z - displacement.z) > kProbeDistance * 0.25f) return false;

    const Vector3 position = m_Character.GetWorldPosition();
    const Vector3 destination = position + allowed;
    EnvironmentSurfaceQuery::SurfaceHit surface;
    return EnvironmentSurfaceQuery::CastDown(collision, destination, destination.y + kGroundProbeHeight,
        position.y - kMaxDropHeight, surface) && surface.Normal.y >= CharacterMovementComponent::kWalkableNormalY;
}

// ===== 細部 =====

void EnemyRobotRangedAIController::OnWaveFired()
{
    if (m_WavesRemaining <= 0) return;

    if (m_Pattern.Aim == BulletPatternAim::LockAtStart)
    {
        m_IsDirectionLocked = true;
    }
    if (--m_WavesRemaining == 0)
    {
        EndPattern();
    }
}

void EnemyRobotRangedAIController::EndPattern()
{
    m_WavesRemaining = 0;
    m_IsDirectionLocked = false;
    m_IsShotDue = false;
    m_CooldownRemaining = m_Shooting.CooldownSeconds;
}

float EnemyRobotRangedAIController::PickInterval()
{
    return std::uniform_real_distribution<float>(m_Pattern.IntervalMinSeconds, m_Pattern.IntervalMaxSeconds)(m_Random);
}

std::optional<Vector3> EnemyRobotRangedAIController::FindTargetPosition() const
{
    const std::shared_ptr<CharacterBase> target = m_Target.lock();
    if (!target || !target->IsAlive() || !m_Character.IsEnemyOf(*target)) return std::nullopt;

    return target->GetWorldPosition();
}

bool EnemyRobotRangedAIController::IsAimed(const Vector3& direction) const
{
    const float wantedYaw = std::atan2(-direction.x, -direction.z);
    const float angle = std::remainder(wantedYaw - m_Character.GetWorldRotation().y, DirectX::XM_2PI);
    return std::abs(angle) <= m_Shooting.AimTolerance;
}
