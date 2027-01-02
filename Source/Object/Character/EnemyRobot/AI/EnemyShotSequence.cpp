#include "Object/Character/EnemyRobot/AI/EnemyShotSequence.h"

#include <algorithm>
#include <cmath>

#include "Object/Bullet/Definition/BulletPatternSettings.h"
#include "Object/Character/EnemyRobot/EnemyRobotBase.h"

using namespace DirectX::SimpleMath;
using State = EnemyRobotActionState;

// ===== 準備 =====

EnemyShotSequence::EnemyShotSequence(const EnemyRobotBase& character, EnemyRobotActionControllerBase& action,
    const EnemyRobotShootingSettings& shooting, const BulletPatternSettings& pattern)
    : m_Character(character), m_Action(action), m_Shooting(shooting), m_Pattern(pattern)
{
}

// ===== 開始 =====

bool EnemyShotSequence::CanStart(const EnemyTargetSight& sight) const
{
    return sight.IsSeen && !IsCoolingDown() && sight.Distance <= m_Shooting.AttackRange && IsAimed(sight.Direction);
}

bool EnemyShotSequence::TryStart(const EnemyTargetSight& sight)
{
    // 射撃中も向きは標的を追う。被弾中などの要求は行動層が拒否する。
    m_Action.SetMoveTarget(sight.Position);
    if (!m_Action.TryStart(State::Shoot)) return false;

    m_WavesRemaining = m_Pattern.Waves;
    m_IsDirectionLocked = false;
    m_SecondsUntilNextShot = PickInterval();
    return true;
}

// ===== 毎フレーム =====

bool EnemyShotSequence::Update(const EnemyTargetSight& sight, float deltaTime)
{
    m_CooldownRemaining = std::max(0.0f, m_CooldownRemaining - deltaTime);
    if (m_WavesRemaining <= 0) return false;

    // 被弾・死亡で射撃動作が中断されたか標的を失ったら、残りの波は撃たない。
    const State state = m_Action.GetState();
    if (!sight.IsSeen || state == State::Damaged || state == State::Vulnerable || state == State::Dead)
    {
        End();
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

bool EnemyShotSequence::OnWaveFired()
{
    if (m_WavesRemaining <= 0) return false;

    if (m_Pattern.Aim == BulletPatternAim::LockAtStart)
    {
        m_IsDirectionLocked = true;
    }
    if (--m_WavesRemaining > 0) return false;

    End();
    return true;
}

// ===== 終了 =====

void EnemyShotSequence::End()
{
    Reset();
    m_CooldownRemaining = m_Shooting.CooldownSeconds;
}

void EnemyShotSequence::Reset()
{
    m_WavesRemaining = 0;
    m_IsDirectionLocked = false;
    m_IsShotDue = false;
}

// ===== 細部 =====

float EnemyShotSequence::PickInterval()
{
    return std::uniform_real_distribution<float>(m_Pattern.IntervalMinSeconds, m_Pattern.IntervalMaxSeconds)(m_Random);
}

bool EnemyShotSequence::IsAimed(const Vector3& direction) const
{
    const float wantedYaw = std::atan2(-direction.x, -direction.z);
    const float angle = std::remainder(wantedYaw - m_Character.GetWorldRotation().y, DirectX::XM_2PI);
    return std::abs(angle) <= m_Shooting.AimTolerance;
}
