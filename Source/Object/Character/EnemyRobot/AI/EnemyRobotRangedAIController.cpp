#include "Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Collision/CollisionSystem.h"
#include "Collision/EnvironmentSurfaceQuery.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

EnemyRobotRangedAIController::EnemyRobotRangedAIController(const EnemyRobotBase& character,
    EnemyRobotActionControllerBase& action, const EnemyRobotShootingSettings& shooting, const BulletPatternSettings& pattern,
    std::weak_ptr<CharacterBase> target)
    : m_Character(character), m_Action(action), m_Shooting(shooting), m_Target(std::move(target)),
    m_Shots(character, action, shooting, pattern)
{
}

// ===== 毎フレーム =====

void EnemyRobotRangedAIController::Update(float deltaTime)
{
    m_Action.SetMoveDirection(std::nullopt);
    m_Action.SetStrafeSpeed(std::nullopt);
    const EnemyTargetSight sight = m_Memory.Look(m_Character, FindTargetPosition());
    if (m_Shots.Update(sight, deltaTime)) return;
    if (TryAttack(sight)) return;
    UpdateMovement(sight, deltaTime);
}

// ===== 出手 =====

bool EnemyRobotRangedAIController::TryAttack(const EnemyTargetSight& sight)
{
    if (sight.Distance < m_Shooting.RetreatDistance || !m_Shots.CanStart(sight) || !m_Character.CanTakeTurn()) return false;

    return m_Shots.TryStart(sight);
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

std::optional<Vector3> EnemyRobotRangedAIController::FindTargetPosition() const
{
    const std::shared_ptr<CharacterBase> target = m_Target.lock();
    if (!target || !target->IsAlive() || !m_Character.IsEnemyOf(*target)) return std::nullopt;

    return target->GetWorldPosition();
}
