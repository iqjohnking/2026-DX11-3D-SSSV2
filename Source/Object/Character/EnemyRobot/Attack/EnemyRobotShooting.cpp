#include "Object/Character/EnemyRobot/Attack/EnemyRobotShooting.h"

#include <cmath>
#include <utility>

#include "Audio/SoundManager.h"
#include "Object/Bullet/BulletManager.h"
#include "Object/Bullet/Definition/BulletPatternLoader.h"
#include "Object/Character/CharacterBase.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 標的が軌道の区域にいて射手も軌道の近くなら、側面視に合わせて銃口と水平の向きを軌道の面へ収め、true を返す。
    bool FitToRail(const CharacterBase& owner, const CharacterBase& target, Vector3& muzzle, Vector3& forward)
    {
        // 軌道の区域の幅の半分。これより離れた敵は通常の撃ち方にする。
        constexpr float kMaxRailOffset = 1.75f;
        const CharacterMovementComponent& rail = target.GetMovement();
        const Vector3 position = owner.GetWorldPosition();
        const std::optional<Vector3> own = rail.FindRailPathPoint(position);
        if (!own || std::hypot(own->x - position.x, own->z - position.z) > kMaxRailOffset) return false;

        const Vector3 start = *rail.FindRailPathPoint(muzzle);
        muzzle.x = start.x;
        muzzle.z = start.z;
        // 向きは元の向きに近い方を選ぶので、向き固定の波は反転しない。
        const Vector3 ahead = rail.GetRailPathDirection(muzzle, 1.0f);
        const Vector3 back = rail.GetRailPathDirection(muzzle, -1.0f);
        forward = (ahead.Dot(forward) >= back.Dot(forward)) ? ahead : back;
        return true;
    }

    // 水平の単位方向を仰角だけ上げた単位方向。
    Vector3 MakeDirection(const Vector3& forward, float pitch)
    {
        Vector3 direction = forward * std::cos(pitch);
        direction.y = std::sin(pitch);
        return direction;
    }

    // 軸のまわりの円錐の中へ一発を散らす。断面に均等に散らし、中央に固まらないようにする。
    Vector3 ScatterInCone(const Vector3& axis, float halfAngle, std::mt19937& random)
    {
        std::uniform_real_distribution<float> unit(0.0f, 1.0f);
        const float offset = halfAngle * std::sqrt(unit(random));
        const float roll = DirectX::XM_2PI * unit(random);
        Vector3 right = axis.Cross(Vector3::Up);
        right.Normalize();
        const Vector3 up = right.Cross(axis);
        return axis * std::cos(offset) + (right * std::cos(roll) + up * std::sin(roll)) * std::sin(offset);
    }

    // 弾と銃口の数によらず、一波につき一度だけ鳴らす。
    void PlayFireSound()
    {
        if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
        {
            sounds->PlayOneShot("RobotFire");
        }
    }
}

// ===== 準備 =====

bool EnemyRobotShooting::Initialize(const EnemyRobotShootingSettings& shooting, const char* path, std::string& error)
{
    BulletPatternSettings pattern;
    if (!BulletPatternLoader::Load(shooting.Pattern, pattern, error))
    {
        error = std::string(path) + ": shooting.pattern: " + error;
        return false;
    }
    std::shared_ptr<BulletType> bulletType = m_Bullets.FindStyle(pattern.BulletStyle);
    if (!bulletType)
    {
        error = std::string(BulletPatternLoader::kPath) + ".patterns." + pattern.Name + ".bulletStyle \"" +
            pattern.BulletStyle + "\" is not in the bullet styles.";
        return false;
    }
    m_Settings = shooting;
    m_Pattern = std::move(pattern);
    m_BulletType = std::move(bulletType);
    return true;
}

// ===== 発射 =====

bool EnemyRobotShooting::FireWave(const CharacterBase& owner, Vector3 muzzle, const CharacterBase* target,
    const std::optional<Vector3>& aimTarget)
{
    // 方位は持ち主の正面。弾の方位は機体の傾きによらない。
    Vector3 forward = Vector3::TransformNormal(Vector3::Forward, owner.GetWorldMatrix());
    forward.y = 0.0f;
    if (forward.LengthSquared() <= 1.0e-6f) return false;

    forward.Normalize();
    const bool isRailShot = target && FitToRail(owner, *target, muzzle, forward);
    if (aimTarget)
    {
        const Vector3 offset = *aimTarget - muzzle;
        m_ShotPitch = std::atan2(offset.y, std::hypot(offset.x, offset.z));
    }
    SpawnWave(owner, muzzle, forward, m_ShotPitch, isRailShot);
    PlayFireSound();
    return true;
}

void EnemyRobotShooting::FireWaveToward(const CharacterBase& owner, std::span<const Vector3> muzzles,
    const CharacterBase* target, const Vector3& aimPoint)
{
    for (Vector3 muzzle : muzzles)
    {
        Vector3 forward = aimPoint - muzzle;
        forward.y = 0.0f;
        if (forward.LengthSquared() <= 1.0e-6f)
        {
            continue;
        }
        forward.Normalize();
        const bool isRailShot = target && FitToRail(owner, *target, muzzle, forward);
        const Vector3 offset = aimPoint - muzzle;
        SpawnWave(owner, muzzle, forward, std::atan2(offset.y, std::hypot(offset.x, offset.z)), isRailShot);
    }
    PlayFireSound();
}

// ===== 細部 =====

void EnemyRobotShooting::SpawnWave(const CharacterBase& owner, const Vector3& muzzle, const Vector3& forward, float pitch,
    bool isRailShot)
{
    const int count = m_Pattern.Count;
    const float spread = DirectX::XMConvertToRadians(m_Pattern.SpreadDegrees);
    const bool isCone = m_Pattern.Shape == BulletPatternShape::Cone;
    // 扇は狙う方向を中心に、角度幅へ等間隔で並べる。
    const float step = (count <= 1) ? 0.0f : spread / static_cast<float>(count - 1);
    const float first = (count <= 1) ? 0.0f : -spread * 0.5f;
    std::uniform_real_distribution<float> scatter(-spread * 0.5f, spread * 0.5f);
    for (int index = 0; index < count; ++index)
    {
        Vector3 direction;
        if (isCone && !isRailShot)
        {
            direction = ScatterInCone(MakeDirection(forward, pitch), spread * 0.5f, m_Random);
        }
        else
        {
            const float angle = isCone ? scatter(m_Random) : first + step * static_cast<float>(index);
            // 軌道の面では上下に、それ以外では左右に広げる。
            direction = isRailShot ? MakeDirection(forward, pitch + angle) :
                Vector3::TransformNormal(MakeDirection(forward, pitch), Matrix::CreateRotationY(angle));
        }
        Bullet bullet;
        bullet.Pose.SetWorldPosition(muzzle);
        bullet.Attack = m_Settings.Attack;
        bullet.Faction = owner.GetFaction();
        bullet.ShooterId = owner.GetId();
        bullet.Velocity = direction * m_Pattern.BulletSpeed;
        bullet.RemainingSeconds = m_Pattern.BulletLifetimeSeconds;
        bullet.Radius = m_Pattern.BulletRadius;
        bullet.Type = m_BulletType;
        bullet.Intensity = m_Pattern.BulletIntensity;
        m_Bullets.Spawn(bullet);
    }
}
