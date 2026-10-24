#include "EnemyRobotRangedAIController.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include "EnemyRobotBase.h"

using namespace DirectX::SimpleMath;

// ===== 初期化 =====
EnemyRobotRangedAIController::EnemyRobotRangedAIController(const EnemyRobotBase& character,
    EnemyRobotActionController& action, const EnemyRobotShootingSettings& shooting, std::weak_ptr<CharacterBase> target)
    : m_Character(character), m_Action(action), m_Shooting(shooting), m_Target(std::move(target))
{
}

// ===== 行動の選択 =====
void EnemyRobotRangedAIController::Update(float deltaTime)
{
    m_CooldownRemaining = std::max(0.0f, m_CooldownRemaining - deltaTime);
    // 標的を見つける距離は Walk の detectionRange を使う。範囲外では向きも変えない。
    const std::optional<Vector3> targetPosition = FindTargetPosition();
    const EnemyRobotActionSettings* walk = m_Character.GetActionSettings().Find(State::Walk);
    Vector3 toward = Vector3::Zero;
    float distance = 0.0f;
    if (targetPosition)
    {
        toward = *targetPosition - m_Character.GetTransform().GetPosition();
        toward.y = 0.0f;
        distance = toward.Length();
    }
    if (!targetPosition || !walk || distance <= 1.0e-6f || distance > walk->DetectionRange)
    {
        m_Action.SetMoveTarget(std::nullopt);
        m_Action.TryStart(State::Idle);
        return;
    }
    // 被弾・射撃・死亡中の要求は行動層が拒否する。射撃中も向きは標的を追う。
    m_Action.SetMoveTarget(targetPosition);
    const State next = SelectAction(toward / distance, distance);
    if (m_Action.TryStart(next) && next == State::Shoot) m_CooldownRemaining = m_Shooting.CooldownSeconds;
}

EnemyRobotRangedAIController::State EnemyRobotRangedAIController::SelectAction(const Vector3& toward, float distance) const
{
    const EnemyRobotActionSettingsSet& actions = m_Character.GetActionSettings();
    if (distance < m_Shooting.RetreatDistance)
        return (actions.WalkBack.MaxSpeed > 0.0f) ? State::WalkBack : State::Idle;
    if (distance > m_Shooting.AttackRange)
        return (actions.Walk.MaxSpeed > 0.0f) ? State::Walk : State::Idle;
    if (m_CooldownRemaining <= 0.0f && IsAimed(toward)) return State::Shoot;
    // 射程内で待機し、行動層がその場で標的へ向ける。
    return State::Idle;
}

// ===== 標的の判定 =====
std::optional<Vector3> EnemyRobotRangedAIController::FindTargetPosition() const
{
    const std::shared_ptr<CharacterBase> target = m_Target.lock();
    if (!target || !target->IsAlive() || !m_Character.IsEnemyOf(*target)) return std::nullopt;
    return target->GetTransform().GetPosition();
}

bool EnemyRobotRangedAIController::IsAimed(const Vector3& direction) const
{
    const float wantedYaw = std::atan2(-direction.x, -direction.z);
    const float angle = std::remainder(wantedYaw - m_Character.GetTransform().GetRotation().y, DirectX::XM_2PI);
    return std::abs(angle) <= m_Shooting.AimTolerance;
}
