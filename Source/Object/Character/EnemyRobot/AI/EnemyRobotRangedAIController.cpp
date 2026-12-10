#include "Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Object/Character/EnemyRobot/EnemyRobotBase.h"
#include "Object/Bullet/Definition/BulletPatternSettings.h"

using namespace DirectX::SimpleMath;

// ===== 初期化 =====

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
    // 標的を見つける距離は Walk の detectionRange を使う。範囲外では向きも変えない。
    const std::optional<Vector3> targetPosition = FindTargetPosition();
    const EnemyRobotActionSettings* walk = m_Character.GetActionSettings().Find(State::Walk);
    Vector3 toward = Vector3::Zero;
    float distance = 0.0f;
    if (targetPosition)
    {
        toward = *targetPosition - m_Character.GetWorldPosition();
        toward.y = 0.0f;
        distance = toward.Length();
    }
    const bool isTargetInRange = targetPosition && walk && distance > 1.0e-6f && distance <= walk->DetectionRange &&
        m_Character.CanEngage(*targetPosition);
    if (isTargetInRange)
    {
        m_Memory.Remember(*targetPosition);
    }
    else if (!targetPosition)
    {
        m_Memory.Forget();
    }
    if (!isTargetInRange || m_Action.GetState() == State::Damaged)
    {
        m_Destination.reset();
    }
    if (m_WavesRemaining > 0)
    {
        // 被弾・死亡で射撃動作が中断されたか標的を失ったら、残りの波は撃たない。
        const State state = m_Action.GetState();
        if (!isTargetInRange || state == State::Damaged || state == State::Dead)
        {
            EndPattern();
        }
        else
        {
            // 射撃中の要求は行動層が拒否する。ShootEnd で待機へ戻った同じフレームに次の波の動作を始める。
            m_Action.SetMoveTarget(m_IsDirectionLocked ? std::nullopt : targetPosition);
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
            return;
        }
    }
    // 浮遊型は撃ち終えた後の冷却中、向きも変えずその場で待つ。
    if (m_Character.IsFlying() && m_CooldownRemaining > 0.0f)
    {
        m_Action.SetMoveTarget(std::nullopt);
        m_Action.TryStart(State::Idle);
        return;
    }
    if (!isTargetInRange)
    {
        // 最後に見た位置まで歩き、着いたら残り時間はそこで待つ。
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
    if (m_Character.IsFlying() && UpdateFlight(*targetPosition, toward / distance, distance, deltaTime)) return;

    // 被弾・射撃・死亡中の要求は行動層が拒否する。射撃中も向きは標的を追う。
    m_Action.SetMoveTarget(targetPosition);
    const State next = SelectAction(toward / distance, distance);
    if (m_Action.TryStart(next) && next == State::Shoot)
    {
        m_WavesRemaining = m_Pattern.Waves;
        m_IsDirectionLocked = false;
        m_SecondsUntilNextShot = PickInterval();
    }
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

bool EnemyRobotRangedAIController::UpdateFlight(const Vector3& target, const Vector3& toward, float distance, float deltaTime)
{
    // 着いたと見なす距離と、一回の移動の上限時間。
    constexpr float kArrivalDistance = 0.15f;
    constexpr float kMaxFlightSeconds = 2.5f;
    const Vector3 position = m_Character.GetWorldPosition();
    if (!m_Destination)
    {
        const State state = m_Action.GetState();
        const bool isOutOfBand = distance > m_Shooting.AttackRange || distance < m_Shooting.RetreatDistance;
        if (!isOutOfBand || state == State::Shoot || state == State::Damaged || state == State::Dead) return false;

        // 射程の中ほどの距離を目指す。
        m_Destination = target - toward * ((m_Shooting.AttackRange + m_Shooting.RetreatDistance) * 0.5f);
        m_IsRetreating = distance < m_Shooting.RetreatDistance;
        m_FlightRemaining = kMaxFlightSeconds;
    }
    Vector3 offset = *m_Destination - position;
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

float EnemyRobotRangedAIController::PickInterval()
{
    return std::uniform_real_distribution<float>(m_Pattern.IntervalMinSeconds, m_Pattern.IntervalMaxSeconds)(m_Random);
}

EnemyRobotRangedAIController::State EnemyRobotRangedAIController::SelectAction(const Vector3& toward, float distance) const
{
    const EnemyRobotActionSettingsSet& actions = m_Character.GetActionSettings();
    if (distance < m_Shooting.RetreatDistance)
    {
        if (actions.WalkBack.MaxSpeed > 0.0f)
        {
            return State::WalkBack;
        }
        return State::Idle;
    }
    if (distance > m_Shooting.AttackRange)
    {
        if (actions.Walk.MaxSpeed > 0.0f)
        {
            return State::Walk;
        }
        return State::Idle;
    }
    if (m_CooldownRemaining <= 0.0f && IsAimed(toward)) return State::Shoot;

    // 射程内で待機し、行動層がその場で標的へ向ける。
    return State::Idle;
}

std::optional<Vector3> EnemyRobotRangedAIController::FindTargetPosition() const
{
    const std::shared_ptr<CharacterBase> target = m_Target.lock();
    if (!target || !target->IsAlive() || !m_Character.IsEnemyOf(*target)) return std::nullopt;

    if (m_Character.IsFlying())
    {
        const BoundingCapsule& capsule = target->GetMovement().GetCapsule();
        return (capsule.StartPoint + capsule.EndPoint) * 0.5f;
    }
    return target->GetWorldPosition();
}

bool EnemyRobotRangedAIController::IsAimed(const Vector3& direction) const
{
    const float wantedYaw = std::atan2(-direction.x, -direction.z);
    const float angle = std::remainder(wantedYaw - m_Character.GetWorldRotation().y, DirectX::XM_2PI);
    return std::abs(angle) <= m_Shooting.AimTolerance;
}
