#include "Object/Character/EnemyRobot/AI/EnemyRobotBossAIController.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Object/Bullet/Definition/BulletPatternSettings.h"
#include "Object/Character/EnemyRobot/EnemyRobotBoss.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

EnemyRobotBossAIController::EnemyRobotBossAIController(const EnemyRobotBoss& character,
    EnemyRobotActionControllerBase& action, const EnemyRobotShootingSettings& shooting, const BulletPatternSettings& pattern,
    std::weak_ptr<CharacterBase> target)
    : m_Character(character), m_Action(action), m_Shooting(shooting), m_Pattern(pattern), m_Target(std::move(target))
{
}

void EnemyRobotBossAIController::Reset()
{
    m_WavesRemaining = 0;
    m_IsDirectionLocked = false;
    m_IsShotDue = false;
    m_IsDischarging = false;
    m_RestRemaining = 0.0f;
    m_Memory.Forget();
}

// ===== 毎フレーム =====

void EnemyRobotBossAIController::Update(float deltaTime)
{
    m_CooldownRemaining = std::max(0.0f, m_CooldownRemaining - deltaTime);
    m_RestRemaining = std::max(0.0f, m_RestRemaining - deltaTime);
    m_Action.SetMoveDirection(std::nullopt);
    m_Action.SetStrafeSpeed(std::nullopt);
    const State state = m_Action.GetState();
    // 放電を終えたか中断されたら休む。
    if (m_IsDischarging && state != State::ElectricAttack)
    {
        m_IsDischarging = false;
        m_RestRemaining = m_Character.GetBossSettings().RestSeconds;
    }
    const EnemyTargetSight sight = UpdatePerception();
    if (UpdateOngoingShot(sight, deltaTime)) return;
    // 放電・被弾・死亡の間は行動層に任せる。
    if (state == State::ElectricAttack || state == State::Damaged || state == State::Dead) return;
    if (TryAttack(sight)) return;
    UpdateMovement(sight, deltaTime);
}

// ===== 感知 =====

// 標的を見つける距離は Walk の detectionRange を使う。
EnemyTargetSight EnemyRobotBossAIController::UpdatePerception()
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

// ===== 射撃中 =====

bool EnemyRobotBossAIController::UpdateOngoingShot(const EnemyTargetSight& sight, float deltaTime)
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

bool EnemyRobotBossAIController::TryAttack(const EnemyTargetSight& sight)
{
    if (!sight.IsSeen || m_RestRemaining > 0.0f) return false;

    m_Action.SetMoveTarget(sight.Position);
    // 近ければ放電、離れていれば撃つ。
    if (sight.Distance <= m_Character.GetElectricAttackSettings().TriggerRange)
    {
        if (!m_Action.TryStart(State::ElectricAttack)) return false;

        m_IsDischarging = true;
        return true;
    }
    if (m_CooldownRemaining > 0.0f || sight.Distance > m_Shooting.AttackRange || !IsAimed(sight.Direction)) return false;
    if (!m_Action.TryStart(State::Shoot)) return false;

    m_WavesRemaining = m_Pattern.Waves;
    m_IsDirectionLocked = false;
    m_SecondsUntilNextShot = PickInterval();
    return true;
}

// ===== 走位 =====

void EnemyRobotBossAIController::UpdateMovement(const EnemyTargetSight& sight, float deltaTime)
{
    const EnemyRobotActionSettings* walk = m_Character.GetActionSettings().Find(State::Walk);
    std::optional<Vector3> goal = sight.Position;
    if (!sight.IsSeen)
    {
        // 最後に見た位置まで進み、着いたら残り時間はそこで待つ。
        goal = m_Memory.Chase(deltaTime);
    }
    m_Action.SetMoveTarget(goal);
    // 休む間はその場で標的を向く。それ以外は停止距離まで寄る。
    bool canWalk = false;
    if (goal && m_RestRemaining <= 0.0f && walk && walk->MaxSpeed > 0.0f)
    {
        const Vector3 offset = *goal - m_Character.GetWorldPosition();
        canWalk = std::hypot(offset.x, offset.z) > walk->StopDistance + EnemyRobotActionControllerBase::kStopDistanceTolerance;
    }
    m_Action.TryStart(canWalk ? State::Walk : State::Idle);
}

// ===== 細部 =====

void EnemyRobotBossAIController::OnWaveFired()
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

void EnemyRobotBossAIController::EndPattern()
{
    m_WavesRemaining = 0;
    m_IsDirectionLocked = false;
    m_IsShotDue = false;
    m_CooldownRemaining = m_Shooting.CooldownSeconds;
    m_RestRemaining = m_Character.GetBossSettings().RestSeconds;
}

float EnemyRobotBossAIController::PickInterval()
{
    return std::uniform_real_distribution<float>(m_Pattern.IntervalMinSeconds, m_Pattern.IntervalMaxSeconds)(m_Random);
}

std::optional<Vector3> EnemyRobotBossAIController::FindTargetPosition() const
{
    const std::shared_ptr<CharacterBase> target = m_Target.lock();
    if (!target || !target->IsAlive() || !m_Character.IsEnemyOf(*target)) return std::nullopt;

    return target->GetWorldPosition();
}

bool EnemyRobotBossAIController::IsAimed(const Vector3& direction) const
{
    const float wantedYaw = std::atan2(-direction.x, -direction.z);
    const float angle = std::remainder(wantedYaw - m_Character.GetWorldRotation().y, DirectX::XM_2PI);
    return std::abs(angle) <= m_Shooting.AimTolerance;
}
