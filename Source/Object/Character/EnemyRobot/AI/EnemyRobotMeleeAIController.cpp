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
    m_ThreatRemaining = std::max(0.0f, m_ThreatRemaining - deltaTime);
    if (current == State::ElectricAttack || current == State::Damaged || current == State::Dead || !m_Character.GetMovement().IsGrounded())
    {
        // 攻撃・被弾・落下の静止時間を、移動の失敗として数えない。
        m_HasProgressPosition = false;
        m_StuckSeconds = 0.0f;
        m_WallApproachSeconds = 0.0f;
        return;
    }
    const std::optional<Vector3> alivePosition = FindTargetPosition();
    const EnemyRobotActionSettings* walk = m_Character.GetActionSettings().Find(State::Walk);
    const Vector3 position = m_Character.GetWorldPosition();
    bool isSeen = false;
    std::optional<Vector3> targetPosition;
    if (!alivePosition || !walk)
    {
        m_Memory.Forget();
    }
    else
    {
        const Vector3 offset = *alivePosition - position;
        isSeen = m_Character.CanEngage(*alivePosition) && std::hypot(offset.x, offset.z) <= walk->DetectionRange;
        if (isSeen)
        {
            m_Memory.Remember(*alivePosition);
        }
        // 見失った後は、最後に見た位置を標的の代わりにする。
        targetPosition = isSeen ? alivePosition : m_Memory.Chase(deltaTime);
    }
    m_Action.SetMoveTarget(targetPosition);
    if (!targetPosition)
    {
        Reset();
        m_Action.TryStart(State::Idle);
        return;
    }
    Vector3 toward = *targetPosition - position;
    toward.y = 0.0f;
    const float distance = toward.Length();
    if (distance > 1.0e-6f) toward /= distance;
    bool isWallBlocked = false;
    const bool canMoveDirect = distance > 1.0e-6f && CanMove(collision, settings, toward, &isWallBlocked);
    if (isSeen && IsTargetInElectricRange(*targetPosition))
    {
        Segment trace;
        trace.StartPoint = m_Character.GetBodyCenter();
        trace.EndPoint = *targetPosition;
        trace.EndPoint.y = trace.StartPoint.y;
        float hitT = 1.0f;
        if (!CollisionSystem::GetInstance()->RaycastStage(trace, hitT) && m_Action.TryStart(State::ElectricAttack))
        {
            Reset();
            return;
        }
    }
    if (UpdateWaiting(settings, deltaTime)) return;
    if (UpdateWallApproach(isWallBlocked, toward, settings, deltaTime)) return;
    if (UpdateStuck(position, canMoveDirect, settings, deltaTime)) return;
    UpdateMovement(collision, settings, *targetPosition, position, toward, current, canMoveDirect, deltaTime);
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

bool EnemyRobotMeleeAIController::UpdateWaiting(const EnemyRobotMeleeAISettings& settings, float deltaTime)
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

void EnemyRobotMeleeAIController::UpdateMovement(const StageCollisionData& collision, const EnemyRobotMeleeAISettings& settings,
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
