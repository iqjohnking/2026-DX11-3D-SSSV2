#include "Object/Character/EnemyRobot/AI/EnemyRobotFlyingAIController.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Object/Character/EnemyRobot/EnemyRobotBase.h"
#include "Object/Bullet/Definition/BulletPatternSettings.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

EnemyRobotFlyingAIController::EnemyRobotFlyingAIController(const EnemyRobotBase& character,
    EnemyRobotActionControllerBase& action, const EnemyRobotShootingSettings& shooting, const BulletPatternSettings& pattern,
    std::weak_ptr<CharacterBase> target)
    : m_Character(character), m_Action(action), m_Shooting(shooting), m_Pattern(pattern), m_Target(std::move(target))
{
}

// ===== 毎フレーム =====

void EnemyRobotFlyingAIController::Update(float deltaTime)
{
    m_CooldownRemaining = std::max(0.0f, m_CooldownRemaining - deltaTime);
    m_Action.SetMoveDirection(std::nullopt);
    m_Action.SetStrafeSpeed(std::nullopt);
    const EnemyTargetSight sight = UpdatePerception();
    if (!sight.IsSeen || m_Action.GetState() == State::Damaged)
    {
        m_Destination.reset();
    }
    if (UpdateOngoingAttack(sight, deltaTime)) return;
    if (TryAttack(sight)) return;
    if (UpdateRest()) return;

    UpdateMovement(sight, deltaTime);
}

// ===== 感知 =====

// 標的を見つける距離は Walk の detectionRange を使う。
EnemyTargetSight EnemyRobotFlyingAIController::UpdatePerception()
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

bool EnemyRobotFlyingAIController::UpdateOngoingAttack(const EnemyTargetSight& sight, float deltaTime)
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

bool EnemyRobotFlyingAIController::TryAttack(const EnemyTargetSight& sight)
{
    if (m_Destination || !sight.IsSeen || m_CooldownRemaining > 0.0f || sight.Distance < m_Shooting.RetreatDistance ||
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

// ===== 休息 =====

// 撃ち終えた後の冷却中は、向きも変えずその場で待つ。
bool EnemyRobotFlyingAIController::UpdateRest()
{
    if (m_CooldownRemaining <= 0.0f) return false;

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

void EnemyRobotFlyingAIController::OnWaveFired()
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

void EnemyRobotFlyingAIController::EndPattern()
{
    m_WavesRemaining = 0;
    m_IsDirectionLocked = false;
    m_IsShotDue = false;
    m_CooldownRemaining = m_Shooting.CooldownSeconds;
}

float EnemyRobotFlyingAIController::PickInterval()
{
    return std::uniform_real_distribution<float>(m_Pattern.IntervalMinSeconds, m_Pattern.IntervalMaxSeconds)(m_Random);
}

std::optional<Vector3> EnemyRobotFlyingAIController::FindTargetPosition() const
{
    const std::shared_ptr<CharacterBase> target = m_Target.lock();
    if (!target || !target->IsAlive() || !m_Character.IsEnemyOf(*target)) return std::nullopt;

    // 上下も狙うので、足元ではなく体の中央を返す。
    const BoundingCapsule& capsule = target->GetMovement().GetCapsule();
    return (capsule.StartPoint + capsule.EndPoint) * 0.5f;
}

bool EnemyRobotFlyingAIController::IsAimed(const Vector3& direction) const
{
    const float wantedYaw = std::atan2(-direction.x, -direction.z);
    const float angle = std::remainder(wantedYaw - m_Character.GetWorldRotation().y, DirectX::XM_2PI);
    return std::abs(angle) <= m_Shooting.AimTolerance;
}
