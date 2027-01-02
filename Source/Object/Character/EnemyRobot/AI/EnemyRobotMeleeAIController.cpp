#include "Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.h"

#include <algorithm>
#include <cmath>
#include "Collision/CollisionSystem.h"

#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"

using namespace DirectX::SimpleMath;

namespace
{
    EnemyStepLimits GetStepLimits(const EnemyRobotMeleeAISettings& settings)
    {
        return {.ProbeDistance = settings.ProbeDistance, .WallTolerance = settings.ProgressDistance,
            .GroundProbeHeight = settings.GroundProbeHeight, .MaxDropHeight = settings.MaxDropHeight};
    }
}

// ===== 準備 =====

EnemyRobotMeleeAIController::EnemyRobotMeleeAIController(
    const EnemyRobotMelee& character, EnemyRobotActionControllerBase& action, EnemyTargetMemory& memory)
    : m_Character(character), m_Action(action), m_Memory(memory), m_ReturnHome(character, action, memory), m_WalkAroundTarget(character, action)
{
}

// ===== 毎フレーム =====

void EnemyRobotMeleeAIController::Update(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings, float deltaTime)
{
    const State current = m_Action.GetState();
    m_Action.SetMoveDirection(std::nullopt);
    m_Action.SetStrafeSpeed(std::nullopt);
    m_ThreatRemaining = std::max(0.0f, m_ThreatRemaining - deltaTime);
    m_TurnRemaining = std::max(0.0f, m_TurnRemaining - deltaTime);
    if (UpdateOngoingAttack(current)) return;

    const EnemyTargetSight sight = m_Memory.Look(m_Character);
    if (WaitForAlertSign(m_Memory, m_Action)) return;

    UpdateTurn(sight, deltaTime);
    if (m_ReturnHome.Update(sight, deltaTime))
    {
        ResetMovement();
        return;
    }
    // 見えていれば今の位置、見失った後は最後に見た位置を行き先にする。
    const Vector3 goal = *m_Memory.GetPosition();
    m_Action.SetMoveTarget(goal);
    if (TryAttack(collision, sight)) return;
    if (UpdateRest(settings, deltaTime)) return;
    UpdateMovement(collision, settings, sight, goal, current, deltaTime);
}

// ===== 出手中 =====

bool EnemyRobotMeleeAIController::UpdateOngoingAttack(State current)
{
    const bool isAttacking = current == State::ElectricAttack || current == State::JumpKick;
    const bool isStunned = current == State::Damaged || current == State::Vulnerable;
    if (!isAttacking && !isStunned && current != State::Dead && m_Character.GetMovement().IsGrounded()) return false;

    // 跳び蹴りの溜めの間は、動く標的を向き続ける。
    if (current == State::JumpKick)
    {
        m_Action.SetMoveTarget(FindEnemyTargetPosition(m_Character, EnemyTargetPoint::Feet));
    }
    // 攻撃か被弾で順番を手放し、しばらく次を取らない。
    if (isAttacking || isStunned)
    {
        m_HasTurn = false;
        m_IsEngaging = false;
        m_TurnRemaining = m_Character.GetWaitingSettings().TurnIntervalSeconds;
    }
    // 攻撃・被弾・落下の静止時間を、移動の失敗として数えない。
    m_HasProgressPosition = false;
    m_StuckSeconds = 0.0f;
    m_WallApproachSeconds = 0.0f;
    return true;
}

// ===== 順番 =====

void EnemyRobotMeleeAIController::UpdateTurn(const EnemyTargetSight& sight, float deltaTime)
{
    // 詰め切れないまま順番を持ち続けない秒数。
    constexpr float kMaxTurnSeconds = 6.0f;
    // 区域の外の標的には近づけないので、順番を取らない。
    if (!sight.IsSeen || !m_Character.IsInArea(*sight.Position))
    {
        m_HasTurn = false;
        m_IsEngaging = false;
        return;
    }
    const EnemyRobotWaitingSettings& waiting = m_Character.GetWaitingSettings();
    if (m_HasTurn)
    {
        m_TurnSeconds += deltaTime;
        if (m_TurnSeconds > kMaxTurnSeconds)
        {
            m_HasTurn = false;
            m_TurnRemaining = waiting.TurnIntervalSeconds;
        }
    }
    else if (m_TurnRemaining <= 0.0f && m_Character.CanTakeTurn())
    {
        m_HasTurn = true;
        m_TurnSeconds = 0.0f;
    }
    m_IsEngaging = m_HasTurn || sight.Distance <= waiting.CounterRange;
}

// ===== 出手 =====

bool EnemyRobotMeleeAIController::TryAttack(const StageCollisionData& collision, const EnemyTargetSight& sight)
{
    if (!sight.IsSeen) return false;

    State attack = State::ElectricAttack;
    if (!IsTargetInElectricRange(*sight.Position))
    {
        const EnemyRobotJumpKick& jumpKick = m_Character.GetJumpKick();
        if (!m_IsEngaging || !jumpKick.CanStart() || !jumpKick.CanReach(collision, *sight.Position)) return false;

        attack = State::JumpKick;
    }
    // 壁越しには攻撃しない。
    Segment trace;
    trace.StartPoint = m_Character.GetBodyCenter();
    trace.EndPoint = *sight.Position;
    trace.EndPoint.y = trace.StartPoint.y;
    float hitT = 1.0f;
    if (CollisionSystem::GetInstance()->RaycastStage(trace, hitT) || !m_Action.TryStart(attack)) return false;

    Reset();
    return true;
}

// ===== 終了 =====

void EnemyRobotMeleeAIController::Reset()
{
    ResetMovement();
    m_Action.SetMoveDirection(std::nullopt);
    m_Action.SetStrafeSpeed(std::nullopt);
}

void EnemyRobotMeleeAIController::ResetMovement()
{
    ResetProgress();
    m_IsWaiting = false;
    m_RetryRemaining = 0.0f;
    m_ThreatRemaining = 0.0f;
}

void EnemyRobotMeleeAIController::ResetProgress()
{
    m_HasProgressPosition = false;
    m_StuckSeconds = 0.0f;
    m_DetourSeconds = 0.0f;
    m_WallApproachSeconds = 0.0f;
    m_DirectionRemaining = 0.0f;
}

// ===== 休息 =====

bool EnemyRobotMeleeAIController::UpdateRest(const EnemyRobotMeleeAISettings& settings, float deltaTime)
{
    if (m_IsWaiting)
    {
        m_RetryRemaining -= deltaTime;
        if (m_RetryRemaining > 0.0f)
        {
            m_Action.TryStart(State::Idle);
            if (m_ThreatRemaining <= 0.0f && m_Action.TryStart(State::ElectricAttack))
            {
                m_ThreatRemaining = settings.ThreatIntervalSeconds;
            }
            return true;
        }
        m_IsWaiting = false;
        m_WallApproachSeconds = 0.0f;
        m_DetourSeconds = 0.0f;
        m_HasProgressPosition = false;
        m_StuckSeconds = 0.0f;
        m_DirectionRemaining = 0.0f;
    }
    return false;
}

// ===== 走位 =====

void EnemyRobotMeleeAIController::UpdateMovement(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings,
    const EnemyTargetSight& sight, const Vector3& goal, State current, float deltaTime)
{
    if (sight.IsSeen && !m_IsEngaging && UpdateWalkAroundTarget(collision, sight)) return;

    const Vector3 position = m_Character.GetWorldPosition();
    const Vector3 destination = m_Character.FindNearestPointInArea(goal);
    Vector3 toward = destination - position;
    toward.y = 0.0f;
    const float distance = toward.Length();
    if (WaitAtAreaEdge(goal, destination, distance)) return;

    m_Action.SetMoveTarget(destination);
    if (distance > 1.0e-6f) toward /= distance;
    // 行き先と水平に重なっている間は、進む向きがないので調べない。
    const EnemyStepResult direct = (distance > 1.0e-6f) ?
        CheckEnemyStep(m_Character, collision, toward, GetStepLimits(settings)) : EnemyStepResult::NoGround;
    const bool canMoveDirect = direct == EnemyStepResult::Clear;
    if (UpdateWallApproach(direct == EnemyStepResult::WallBlocked, toward, settings, deltaTime)) return;
    if (UpdateStuck(position, canMoveDirect, settings, deltaTime)) return;
    UpdateWalk(collision, settings, destination, position, toward, current, canMoveDirect, deltaTime);
}

bool EnemyRobotMeleeAIController::WaitAtAreaEdge(const Vector3& goal, const Vector3& destination, float distance)
{
    if (m_Character.IsInArea(goal)) return false;

    const float stopDistance = m_Character.GetActionSettings().Walk.StopDistance + EnemyRobotActionControllerBase::kStopDistanceTolerance;
    if (distance > stopDistance && m_Character.CanWalkToward(destination)) return false;

    ResetProgress();
    m_Action.SetStrafeSpeed(0.0f);
    m_Action.TryStart(State::Idle);
    return true;
}

bool EnemyRobotMeleeAIController::UpdateWalkAroundTarget(const StageCollisionData& collision, const EnemyTargetSight& sight)
{
    if (sight.Distance > m_Character.GetWaitingSettings().OrbitRadius + 1.0f || !m_Character.IsInArea(*sight.Position)) return false;

    ResetProgress();
    m_WalkAroundTarget.Update(collision, sight);
    return true;
}

bool EnemyRobotMeleeAIController::UpdateWallApproach(bool isWallBlocked, const Vector3& toward,
    const EnemyRobotMeleeAISettings& settings, float deltaTime)
{
    if (!isWallBlocked)
    {
        m_WallApproachSeconds = 0.0f;
    }
    else if (m_DirectionRemaining <= 0.0f && m_DetourSeconds <= 0.0f)
    {
        // 壁を見つけてもすぐには回避しない。落下先がないだけの場合は進ませない。
        m_WallApproachSeconds += deltaTime;
        if (m_WallApproachSeconds < settings.WallApproachSeconds)
        {
            // この間は、回避失敗や放電待ちの時間に含めない。
            m_HasProgressPosition = false;
            m_StuckSeconds = 0.0f;
            m_Action.SetMoveDirection(toward);
            m_Action.TryStart(State::Walk);
            return true;
        }
    }
    return false;
}

bool EnemyRobotMeleeAIController::UpdateStuck(const Vector3& position, bool canMoveDirect,
    const EnemyRobotMeleeAISettings& settings, float deltaTime)
{
    Vector3 progress = position - m_ProgressPosition;
    progress.y = 0.0f;
    if (!m_HasProgressPosition || progress.LengthSquared() >= settings.ProgressDistance * settings.ProgressDistance)
    {
        m_ProgressPosition = position;
        m_HasProgressPosition = true;
        m_StuckSeconds = 0.0f;
    }
    else
    {
        m_StuckSeconds += deltaTime;
    }
    // 壁に沿って動けても、回避が長引く場合は一度停止して再試行する。
    if (!canMoveDirect || m_DirectionRemaining > 0.0f)
    {
        m_DetourSeconds += deltaTime;
    }
    else
    {
        m_DetourSeconds = 0.0f;
    }
    if (m_StuckSeconds >= settings.StuckSeconds || m_DetourSeconds >= settings.DetourTimeoutSeconds)
    {
        m_IsWaiting = true;
        m_RetryRemaining = settings.RetrySeconds;
        m_Action.TryStart(State::Idle);
        return true;
    }
    return false;
}

void EnemyRobotMeleeAIController::UpdateWalk(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings,
    const Vector3& targetPosition, const Vector3& position, const Vector3& toward, State current, bool canMoveDirect, float deltaTime)
{
    const EnemyStepLimits limits = GetStepLimits(settings);
    m_DirectionRemaining = std::max(0.0f, m_DirectionRemaining - deltaTime);
    if (m_DirectionRemaining > 0.0f && CheckEnemyStep(m_Character, collision, m_DetourDirection, limits) == EnemyStepResult::Clear)
    {
        m_Action.SetMoveDirection(m_DetourDirection);
        m_Action.TryStart(State::Walk);
        return;
    }
    if (canMoveDirect)
    {
        m_DirectionRemaining = 0.0f;
        const State moveState = (current == State::Run || current == State::WalkBack) ? current : State::Walk;
        // 標的が下にいる場合は、水平の停止距離に入っても縁まで進む。
        // 着地面と壁は CheckEnemyStep で確認済み。後退の明示要求は維持する。
        const bool isTargetBelow = targetPosition.y < position.y - settings.GroundProbeHeight;
        if (isTargetBelow && moveState != State::WalkBack)
        {
            m_Action.SetMoveDirection(toward);
            m_Action.TryStart(moveState);
            return;
        }
        m_Action.TryStart(CanApproach(targetPosition, moveState) ? moveState : State::Idle);
        return;
    }
    const float angle = DirectX::XMConvertToRadians(settings.CandidateAngleDegrees);
    for (const float sign : {1.0f, -1.0f})
    {
        const Vector3 candidate = Vector3::TransformNormal(toward, Matrix::CreateRotationY(angle * sign));
        if (CheckEnemyStep(m_Character, collision, candidate, limits) == EnemyStepResult::Clear)
        {
            m_DetourDirection = candidate;
            m_DirectionRemaining = settings.DirectionHoldSeconds;
            m_Action.SetMoveDirection(candidate);
            m_Action.TryStart(State::Walk);
            return;
        }
    }
    m_Action.TryStart(State::Idle);
}

bool EnemyRobotMeleeAIController::IsTargetInElectricRange(const Vector3& targetPosition) const
{
    const EnemyRobotElectricAttackSettings& settings = m_Character.GetElectricAttackSettings();
    const Vector3 toward = targetPosition - m_Character.GetWorldPosition();
    if (settings.TriggerRange <= 0.0f) return false;

    return toward.LengthSquared() <= settings.TriggerRange * settings.TriggerRange;
}

bool EnemyRobotMeleeAIController::CanApproach(const Vector3& targetPosition, State moveState) const
{
    const EnemyRobotActionSettings* settings = m_Character.GetActionSettings().Find(moveState);
    if (!settings || settings->MaxSpeed <= 0.0f) return false;

    Vector3 toward = targetPosition - m_Character.GetWorldPosition();
    toward.y = 0.0f;
    const float distance = toward.Length();
    // 仲間から聞いた位置は探知距離より遠いこともあるので、ここでは距離の上限を調べない。
    if (distance <= 1.0e-6f) return false;

    // 後退は停止距離の内側でも続ける。
    if (moveState == State::WalkBack) return true;

    return distance > settings->StopDistance + EnemyRobotActionControllerBase::kStopDistanceTolerance;
}
