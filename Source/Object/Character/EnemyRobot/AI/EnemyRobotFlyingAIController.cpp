#include "Object/Character/EnemyRobot/AI/EnemyRobotFlyingAIController.h"

#include <cmath>
#include <utility>

#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

EnemyRobotFlyingAIController::EnemyRobotFlyingAIController(const EnemyRobotBase& character,
    EnemyRobotActionControllerBase& action, const EnemyRobotShootingSettings& shooting, const BulletPatternSettings& pattern,
    std::weak_ptr<CharacterBase> target)
    : m_Character(character), m_Action(action), m_Shooting(shooting), m_Target(std::move(target)),
    m_Shots(character, action, shooting, pattern)
{
}

// ===== 毎フレーム =====

void EnemyRobotFlyingAIController::Update(float deltaTime)
{
    m_Action.SetMoveDirection(std::nullopt);
    m_Action.SetStrafeSpeed(std::nullopt);
    const EnemyTargetSight sight = m_Memory.Look(m_Character, FindTargetPosition());
    if (!sight.IsSeen || m_Action.GetState() == State::Damaged)
    {
        m_Destination.reset();
    }
    if (m_Shots.Update(sight, deltaTime)) return;
    if (TryAttack(sight)) return;
    if (UpdateRest()) return;

    UpdateMovement(sight, deltaTime);
}

// ===== 出手 =====

bool EnemyRobotFlyingAIController::TryAttack(const EnemyTargetSight& sight)
{
    if (m_Destination || sight.Distance < m_Shooting.RetreatDistance || !m_Shots.CanStart(sight) ||
        !m_Character.CanTakeTurn()) return false;

    return m_Shots.TryStart(sight);
}

// ===== 休息 =====

// 撃ち終えた後の冷却中は、向きも変えずその場で待つ。
bool EnemyRobotFlyingAIController::UpdateRest()
{
    if (!m_Shots.IsCoolingDown()) return false;

    m_Action.SetMoveTarget(std::nullopt);
    m_Action.TryStart(State::Idle);
    return true;
}

// ===== 走位 =====

void EnemyRobotFlyingAIController::UpdateMovement(const EnemyTargetSight& sight, float deltaTime)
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
    if (UpdateFlight(sight, deltaTime)) return;

    // 射程の外なら寄り、近すぎれば下がる。射程内は待機し、行動層がその場で標的へ向ける。
    m_Action.SetMoveTarget(sight.Position);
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

bool EnemyRobotFlyingAIController::UpdateFlight(const EnemyTargetSight& sight, float deltaTime)
{
    // 着いたと見なす距離と、一回の移動の上限時間。
    constexpr float kArrivalDistance = 0.15f;
    constexpr float kMaxFlightSeconds = 2.5f;
    if (!m_Destination)
    {
        const State state = m_Action.GetState();
        const bool isOutOfBand = sight.Distance > m_Shooting.AttackRange || sight.Distance < m_Shooting.RetreatDistance;
        if (!isOutOfBand || state == State::Shoot || state == State::Damaged || state == State::Dead) return false;

        // 射程の中ほどの距離を目指す。
        m_Destination = *sight.Position - sight.Direction * ((m_Shooting.AttackRange + m_Shooting.RetreatDistance) * 0.5f);
        m_IsRetreating = sight.Distance < m_Shooting.RetreatDistance;
        m_FlightRemaining = kMaxFlightSeconds;
    }
    Vector3 offset = *m_Destination - m_Character.GetWorldPosition();
    offset.y = 0.0f;
    const float remaining = offset.Length();
    m_FlightRemaining -= deltaTime;
    if (remaining <= kArrivalDistance || m_FlightRemaining <= 0.0f)
    {
        m_Destination.reset();
        return false;
    }
    // 後退は標的の方を向いたまま下がる。行動層の WalkBack は指定方向の逆へ進む。
    offset /= remaining;
    m_Action.SetMoveTarget(m_Destination);
    m_Action.SetMoveDirection(m_IsRetreating ? -offset : offset);
    m_Action.TryStart(m_IsRetreating ? State::WalkBack : State::Walk);
    return true;
}

// ===== 細部 =====

std::optional<Vector3> EnemyRobotFlyingAIController::FindTargetPosition() const
{
    const std::shared_ptr<CharacterBase> target = m_Target.lock();
    if (!target || !target->IsAlive() || !m_Character.IsEnemyOf(*target)) return std::nullopt;

    // 上下も狙うので、足元ではなく体の中央を返す。
    const BoundingCapsule& capsule = target->GetMovement().GetCapsule();
    return (capsule.StartPoint + capsule.EndPoint) * 0.5f;
}
