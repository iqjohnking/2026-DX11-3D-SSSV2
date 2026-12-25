#include "Object/Character/EnemyRobot/AI/EnemyWalkAroundTarget.h"

#include <algorithm>

#include "Collision/EnvironmentSurfaceQuery.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;
using State = EnemyRobotActionState;

namespace
{
    // 周回で進む先の許容範囲。歩ける坂は通し、段差の上からは降りない。
    constexpr EnemyStepLimits kWalkAroundStepLimits{.ProbeDistance = 0.6f, .WallTolerance = 0.15f, .GroundProbeHeight = 0.5f, .MaxDropHeight = 0.5f};
}

// ===== 準備 =====

EnemyWalkAroundTarget::EnemyWalkAroundTarget(const EnemyRobotBase& character, EnemyRobotActionControllerBase& action)
    : m_Character(character), m_Action(action)
{
}

// ===== 毎フレーム =====

void EnemyWalkAroundTarget::Update(const StageCollisionData& collision, const EnemyTargetSight& sight)
{
    const EnemyRobotWaitingSettings& waiting = m_Character.GetWaitingSettings();
    m_Action.SetStrafeSpeed(waiting.OrbitSpeed);
    // 軌道の区域は回れない。標的が区域の外にいる間も回らず、その場で標的を向いて待つ。
    if (m_Character.GetMovement().GetAreaMovementSettings().RailPathPoints.empty() && m_Character.IsInArea(*sight.Position))
    {
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            // 円の接線に、半径へ戻す分を足した向き。
            Vector3 direction = Vector3::Up.Cross(-sight.Direction) * m_DirectionSign +
                sight.Direction * std::clamp(sight.Distance - waiting.OrbitRadius, -1.0f, 1.0f);
            direction.Normalize();
            if (CheckEnemyStep(m_Character, collision, direction, kWalkAroundStepLimits) == EnemyStepResult::Clear)
            {
                m_Action.SetMoveDirection(direction);
                m_Action.TryStart(State::Walk);
                return;
            }
            // 壁や崖に当たる向きは反転する。
            m_DirectionSign = -m_DirectionSign;
        }
    }
    m_Action.TryStart(State::Idle);
}

// ===== 細部 =====

EnemyStepResult CheckEnemyStep(const EnemyRobotBase& character, const StageCollisionData& collision,
    const Vector3& direction, const EnemyStepLimits& limits)
{
    const Vector3 displacement = direction * limits.ProbeDistance;
    const Vector3 allowed = character.GetMovement().ConstrainBodyPush(character.GetWorldTransform(), collision, displacement);
    Vector3 difference = allowed - displacement;
    difference.y = 0.0f;
    if (difference.LengthSquared() > limits.WallTolerance * limits.WallTolerance) return EnemyStepResult::WallBlocked;

    const Vector3 position = character.GetWorldPosition();
    const Vector3 destination = position + allowed;
    EnvironmentSurfaceQuery::SurfaceHit surface;
    // 下りだけは許容落差まで着地面を探す。滑り落ちる急斜面は着地面にしない。
    const bool hasGround = EnvironmentSurfaceQuery::CastDown(collision, destination,
        destination.y + limits.GroundProbeHeight, position.y - limits.MaxDropHeight, surface) &&
        surface.Normal.y >= CharacterMovementComponent::kWalkableNormalY &&
        character.CanStepOnto(surface.Position);
    return hasGround ? EnemyStepResult::Clear : EnemyStepResult::NoGround;
}
