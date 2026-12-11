#include "Object/Character/EnemyRobot/Attack/EnemyRobotShooting.h"

#include <cmath>
#include <utility>

#include "Audio/SoundManager.h"
#include "Object/Bullet/BulletManager.h"
#include "Object/Bullet/Definition/BulletPatternLoader.h"
#include "Object/Character/CharacterBase.h"

using namespace DirectX::SimpleMath;

// ===== 準備 =====

bool EnemyRobotShooting::Initialize(const EnemyRobotShootingSettings& shooting, const char* path, std::string& error)
{
    BulletPatternSettings pattern;
    if (!BulletPatternLoader::Load(shooting.Pattern, pattern, error))
    {
        error = std::string(path) + ": shooting.pattern: " + error;
        return false;
    }
    if (!m_Bullets.FindStyle(pattern.BulletStyle))
    {
        error = std::string(BulletPatternLoader::kPath) + ".patterns." + pattern.Name + ".bulletStyle \"" +
            pattern.BulletStyle + "\" is not in the bullet styles.";
        return false;
    }
    m_Settings = shooting;
    m_Pattern = std::move(pattern);
    return true;
}

// ===== 発射 =====

bool EnemyRobotShooting::FireWave(const CharacterBase& owner, Vector3 muzzle, const CharacterBase* target,
    const std::optional<Vector3>& aimTarget)
{
    // 方位は持ち主の正面。弾の方位は機体の傾きによらない。
    const std::shared_ptr<BulletType> type = m_Bullets.FindStyle(m_Pattern.BulletStyle);
    Vector3 forward = Vector3::TransformNormal(Vector3::Forward, owner.GetWorldMatrix());
    forward.y = 0.0f;
    if (forward.LengthSquared() <= 1.0e-6f) return false;

    forward.Normalize();
    // 標的が軌道の区域にいて自分も軌道の近くなら、側面視に合わせて弾を軌道の面へ収め、扇を上下に開く。
    bool isRailShot = false;
    if (target)
    {
        // 軌道の区域の幅の半分。これより離れた敵は通常の撃ち方にする。
        constexpr float kMaxRailOffset = 1.75f;
        const CharacterMovementComponent& rail = target->GetMovement();
        const Vector3 position = owner.GetWorldPosition();
        const std::optional<Vector3> own = rail.FindRailPathPoint(position);
        if (own && std::hypot(own->x - position.x, own->z - position.z) <= kMaxRailOffset)
        {
            const Vector3 start = *rail.FindRailPathPoint(muzzle);
            muzzle.x = start.x;
            muzzle.z = start.z;
            // 向きは機体の正面に近い方を選ぶので、向き固定の波は反転しない。
            const Vector3 ahead = rail.GetRailPathDirection(muzzle, 1.0f);
            const Vector3 back = rail.GetRailPathDirection(muzzle, -1.0f);
            forward = (ahead.Dot(forward) >= back.Dot(forward)) ? ahead : back;
            isRailShot = true;
        }
    }
    if (aimTarget)
    {
        const Vector3 offset = *aimTarget - muzzle;
        m_ShotPitch = std::atan2(offset.y, std::hypot(offset.x, offset.z));
    }
    // 一波の弾を正面を中心に角度幅へ等間隔で並べる。
    const int count = m_Pattern.Count;
    const float spread = DirectX::XMConvertToRadians(m_Pattern.SpreadDegrees);
    const float step = (count <= 1) ? 0.0f : spread / static_cast<float>(count - 1);
    const float first = (count <= 1) ? 0.0f : -spread * 0.5f;
    for (int index = 0; index < count; ++index)
    {
        const float angle = first + step * static_cast<float>(index);
        const float pitch = m_ShotPitch + (isRailShot ? angle : 0.0f);
        Vector3 direction = forward * std::cos(pitch);
        direction.y = std::sin(pitch);
        const Matrix turn = Matrix::CreateRotationY(isRailShot ? 0.0f : angle);
        Bullet bullet;
        bullet.Pose.SetWorldPosition(muzzle);
        bullet.Attack = m_Settings.Attack;
        bullet.Faction = owner.GetFaction();
        bullet.Velocity = Vector3::TransformNormal(direction, turn) * m_Pattern.BulletSpeed;
        bullet.RemainingSeconds = m_Pattern.BulletLifetimeSeconds;
        bullet.Radius = m_Pattern.BulletRadius;
        bullet.Type = type;
        bullet.Intensity = m_Pattern.BulletIntensity;
        m_Bullets.Spawn(bullet);
    }
    // 弾の数によらず、一波につき一度だけ鳴らす。
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->PlayOneShot("RobotFire");
    }
    return true;
}
