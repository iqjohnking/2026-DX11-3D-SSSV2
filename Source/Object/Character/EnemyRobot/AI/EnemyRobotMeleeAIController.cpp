#include "Object/Character/EnemyRobot/AI/EnemyRobotMeleeAIController.h"

#include <utility>

#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;

// ===== 初期化 =====
EnemyRobotMeleeAIController::EnemyRobotMeleeAIController(
    const EnemyRobotBase& character, EnemyRobotActionController& action, std::weak_ptr<CharacterBase> target)
    : m_Character(character), m_Action(action), m_Target(std::move(target))
{
}

// ===== 行動の選択 =====
void EnemyRobotMeleeAIController::Update()
{
    const State current = m_Action.GetState();
    if (current == State::ElectricAttack) return;

    const std::optional<Vector3> targetPosition = FindTargetPosition();
    m_Action.SetMoveTarget(targetPosition);
    if (targetPosition && IsTargetInElectricRange(*targetPosition) && m_Action.TryStart(State::ElectricAttack)) return;

    // 走りと後退は明示要求でだけ始まり、移動できる間は維持する。自動では Walk だけを選ぶ。
    const State moveState = (current == State::Run || current == State::WalkBack) ? current : State::Walk;
    const bool isApproach = targetPosition && CanApproach(*targetPosition, moveState);
    m_Action.TryStart(isApproach ? moveState : State::Idle);
}

// ===== 標的の判定 =====
std::optional<Vector3> EnemyRobotMeleeAIController::FindTargetPosition() const
{
    const std::shared_ptr<CharacterBase> target = m_Target.lock();
    if (!target || !target->IsAlive() || !m_Character.IsEnemyOf(*target)) return std::nullopt;

    return target->GetTransform().GetPosition();
}

bool EnemyRobotMeleeAIController::IsTargetInElectricRange(const Vector3& targetPosition) const
{
    const EnemyRobotElectricAttackSettings& settings = m_Character.GetElectricAttackSettings();
    const Vector3 toward = targetPosition - m_Character.GetTransform().GetPosition();
    if (settings.TriggerRange <= 0.0f) return false;

    return toward.LengthSquared() <= settings.TriggerRange * settings.TriggerRange;
}

bool EnemyRobotMeleeAIController::CanApproach(const Vector3& targetPosition, State moveState) const
{
    const EnemyRobotActionSettings* settings = m_Character.GetActionSettings().Find(moveState);
    if (!settings || settings->MaxSpeed <= 0.0f) return false;

    Vector3 toward = targetPosition - m_Character.GetTransform().GetPosition();
    toward.y = 0.0f;
    const float distance = toward.Length();
    if (distance <= 1.0e-6f || distance > settings->DetectionRange) return false;

    // 後退は停止距離の内側でも続ける。
    if (moveState == State::WalkBack) return true;

    return distance > settings->StopDistance + EnemyRobotActionController::kStopDistanceTolerance;
}
