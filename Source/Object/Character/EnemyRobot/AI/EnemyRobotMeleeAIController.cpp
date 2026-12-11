#include "Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.h"

#include <utility>
#include <algorithm>
#include <cmath>
#include "Collision/CollisionSystem.h"
#include "Collision/EnvironmentSurfaceQuery.h"

#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"

using namespace DirectX::SimpleMath;

// ===== 初期化 =====

// ===== 準備 =====

EnemyRobotMeleeAIController::EnemyRobotMeleeAIController(
    const EnemyRobotMelee& character, EnemyRobotActionControllerBase& action, std::weak_ptr<CharacterBase> target)
    : m_Character(character), m_Action(action), m_Target(std::move(target))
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

    const EnemyTargetSight sight = UpdatePerception();
    // 見失った後は、最後に見た位置を行き先にする。
    const std::optional<Vector3> goal = sight.IsSeen ? sight.Position : m_Memory.Chase(deltaTime);
    m_Action.SetMoveTarget(goal);
    UpdateTurn(sight, deltaTime);
    if (!goal)
    {
        Reset();
        m_Action.TryStart(State::Idle);
        return;
    }
    if (TryAttack(sight)) return;
    if (UpdateRest(settings, deltaTime)) return;
    UpdateMovement(collision, settings, sight, *goal, current, deltaTime);
}

// ===== 出手中 =====

bool EnemyRobotMeleeAIController::UpdateOngoingAttack(State current)
{
    if (current != State::ElectricAttack && current != State::Damaged && current != State::Dead &&
        m_Character.GetMovement().IsGrounded()) return false;

    // 放電か被弾で順番を手放し、しばらく次を取らない。
    if (current == State::ElectricAttack || current == State::Damaged)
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

// ===== 感知 =====

// 標的を見つける距離は Walk の detectionRange を使う。
EnemyTargetSight EnemyRobotMeleeAIController::UpdatePerception()
{
    EnemyTargetSight sight;
    sight.Position = FindTargetPosition();
    const EnemyRobotActionSettings* walk = m_Character.GetActionSettings().Find(State::Walk);
    if (!sight.Position || !walk)
    {
        m_Memory.Forget();
        return sight;
    }
    Vector3 toward = *sight.Position - m_Character.GetWorldPosition();
    toward.y = 0.0f;
    sight.Distance = toward.Length();
    if (sight.Distance > 1.0e-6f)
    {
        sight.Direction = toward / sight.Distance;
    }
    sight.IsSeen = m_Character.CanEngage(*sight.Position) && sight.Distance <= walk->DetectionRange;
    if (sight.IsSeen)
    {
        m_Memory.Remember(*sight.Position);
    }
    return sight;
}

// ===== 順番 =====

void EnemyRobotMeleeAIController::UpdateTurn(const EnemyTargetSight& sight, float deltaTime)
{
    // 詰め切れないまま順番を持ち続けない秒数。
    constexpr float kMaxTurnSeconds = 6.0f;
    if (!sight.IsSeen)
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

bool EnemyRobotMeleeAIController::TryAttack(const EnemyTargetSight& sight)
{
    if (!sight.IsSeen || !IsTargetInElectricRange(*sight.Position)) return false;

    // 壁越しには放電しない。
    Segment trace;
    trace.StartPoint = m_Character.GetBodyCenter();
    trace.EndPoint = *sight.Position;
    trace.EndPoint.y = trace.StartPoint.y;
    float hitT = 1.0f;
    if (CollisionSystem::GetInstance()->RaycastStage(trace, hitT) || !m_Action.TryStart(State::ElectricAttack)) return false;

    Reset();
    return true;
}

// ===== 終了 =====

void EnemyRobotMeleeAIController::Reset()
{
    m_HasProgressPosition = false;
    m_IsWaiting = false;
    m_StuckSeconds = 0.0f;
    m_WallApproachSeconds = 0.0f;
    m_DetourSeconds = 0.0f;
    m_DirectionRemaining = 0.0f;
    m_RetryRemaining = 0.0f;
    m_ThreatRemaining = 0.0f;
    m_Action.SetMoveDirection(std::nullopt);
    m_Action.SetStrafeSpeed(std::nullopt);
}

// ===== 細部 =====

bool EnemyRobotMeleeAIController::CanMove(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings, const Vector3& direction, bool* outIsWallBlocked) const
{
    const Vector3 displacement = direction * settings.ProbeDistance;
    const Vector3 allowed = m_Character.GetMovement().ConstrainBodyPush(m_Character.GetWorldTransform(), collision, displacement);
    Vector3 difference = allowed - displacement;
    difference.y = 0.0f;
    const bool isWallBlocked = difference.LengthSquared() > settings.ProgressDistance * settings.ProgressDistance;
    if (outIsWallBlocked)
    {
        *outIsWallBlocked = isWallBlocked;
    }
    if (isWallBlocked) return false;

    const Vector3 position = m_Character.GetWorldPosition();
    const Vector3 destination = position + allowed;
    EnvironmentSurfaceQuery::SurfaceHit surface;
    // 壁の判定は維持し、下りだけは許容落差まで着地面を探す。滑り落ちる急斜面は着地面にしない。
    return EnvironmentSurfaceQuery::CastDown(collision, destination,
        destination.y + settings.GroundProbeHeight, position.y - settings.MaxDropHeight, surface) &&
        surface.Normal.y >= CharacterMovementComponent::kWalkableNormalY;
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
    if (sight.IsSeen && !m_IsEngaging && UpdateOrbit(collision, settings, sight)) return;

    const Vector3 position = m_Character.GetWorldPosition();
    Vector3 toward = goal - position;
    toward.y = 0.0f;
    const float distance = toward.Length();
    if (distance > 1.0e-6f) toward /= distance;
    bool isWallBlocked = false;
    const bool canMoveDirect = distance > 1.0e-6f && CanMove(collision, settings, toward, &isWallBlocked);
    if (UpdateWallApproach(isWallBlocked, toward, settings, deltaTime)) return;
    if (UpdateStuck(position, canMoveDirect, settings, deltaTime)) return;
    UpdateWalk(collision, settings, goal, position, toward, current, canMoveDirect, deltaTime);
}

bool EnemyRobotMeleeAIController::UpdateOrbit(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings,
    const EnemyTargetSight& sight)
{
    const EnemyRobotWaitingSettings& waiting = m_Character.GetWaitingSettings();
    if (sight.Distance > waiting.OrbitRadius + 1.0f) return false;

    // 周回中は移動の失敗を数えない。
    m_HasProgressPosition = false;
    m_StuckSeconds = 0.0f;
    m_DetourSeconds = 0.0f;
    m_WallApproachSeconds = 0.0f;
    m_DirectionRemaining = 0.0f;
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
            if (CanMove(collision, settings, direction))
            {
                m_Action.SetMoveDirection(direction);
                m_Action.TryStart(State::Walk);
                return true;
            }
            // 壁や崖に当たる向きは反転する。
            m_OrbitSign = -m_OrbitSign;
        }
    }
    m_Action.TryStart(State::Idle);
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
    m_DirectionRemaining = std::max(0.0f, m_DirectionRemaining - deltaTime);
    if (m_DirectionRemaining > 0.0f && CanMove(collision, settings, m_DetourDirection))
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
        // 着地面と壁は CanMove で確認済み。後退の明示要求は維持する。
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
        if (CanMove(collision, settings, candidate))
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

std::optional<Vector3> EnemyRobotMeleeAIController::FindTargetPosition() const
{
    const std::shared_ptr<CharacterBase> target = m_Target.lock();
    if (!target || !target->IsAlive() || !m_Character.IsEnemyOf(*target)) return std::nullopt;

    return target->GetWorldPosition();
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
    if (distance <= 1.0e-6f || distance > settings->DetectionRange) return false;

    // 後退は停止距離の内側でも続ける。
    if (moveState == State::WalkBack) return true;

    return distance > settings->StopDistance + EnemyRobotActionControllerBase::kStopDistanceTolerance;
}
