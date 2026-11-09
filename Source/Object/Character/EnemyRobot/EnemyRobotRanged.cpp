#include "Object/Character/EnemyRobot/EnemyRobotRanged.h"

#include <cmath>
#include <optional>
#include <utility>

#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"
#include "Object/Projectile/BulletManager.h"
#include "Object/Projectile/Definition/BulletPatternLoader.h"

using namespace DirectX::SimpleMath;

// ===== 初期化 =====
EnemyRobotRanged::EnemyRobotRanged(ObjectManager& objects, CollisionSystem& collision, std::weak_ptr<CharacterBase> target, std::shared_ptr<ParticleManager> particles, BulletManager& bullets)
    : EnemyRobotBase(objects, collision, std::move(particles), false), m_Bullets(bullets),
    m_AIController(*this, GetActionController(), m_Shooting, m_Pattern, std::move(target))
{
}

bool EnemyRobotRanged::InitializeVariant(EnemyRobotData& outData, std::string& error)
{
    EnemyRobotData data;
    EnemyRobotShootingSettings shooting;
    if (!EnemyRobotDataLoader::LoadRangedCharacter(data, shooting, error)) return false;

    // 停止距離が射程以上だと、射程の外で Walk のまま止まってしまう。
    if (data.Actions.Walk.StopDistance >= shooting.AttackRange)
    {
        error = std::string(EnemyRobotDataLoader::kRangedCharacterPath) +
            ": actions.Walk.stopDistance must be below shooting.attackRange.";
        return false;
    }
    BulletPatternSettings pattern;
    if (!BulletPatternLoader::Load(shooting.Pattern, pattern, error))
    {
        error = std::string(EnemyRobotDataLoader::kRangedCharacterPath) + ": shooting.pattern: " + error;
        return false;
    }
    const std::optional<std::uint32_t> style = m_Bullets.FindStyle(pattern.ProjectileStyle);
    if (!style)
    {
        error = std::string(BulletPatternLoader::kPath) + ".patterns." + pattern.Name + ".projectileStyle \"" +
            pattern.ProjectileStyle + "\" is not in the bullet styles.";
        return false;
    }
    outData = std::move(data);
    m_Shooting = std::move(shooting);
    m_Pattern = std::move(pattern);
    m_ProjectileStyleIndex = *style;
    return true;
}

// ===== 行動の選択と射撃 =====
void EnemyRobotRanged::UpdateAI(float deltaTime)
{
    m_AIController.Update(deltaTime);
}

void EnemyRobotRanged::OnShootEvent()
{
    // 発射位置と向きはロボットの Transform に合わせる。弾は水平に飛ぶ。
    // 向きを固定するパターンでは AI が向きを変えないため、正面が一波目と同じ方向になる。
    const Matrix world = GetTransform().GetWorldMatrix();
    Vector3 forward = Vector3::TransformNormal(Vector3::Forward, world);
    forward.y = 0.0f;
    if (forward.LengthSquared() <= 1.0e-6f) return;

    forward.Normalize();
    const Vector3 muzzle = Vector3::Transform(m_Shooting.MuzzleOffset, world);
    // 一波の弾を正面を中心に角度幅へ等間隔で並べる。
    const int count = m_Pattern.Count;
    const float spread = DirectX::XMConvertToRadians(m_Pattern.SpreadDegrees);
    const float step = (count <= 1) ? 0.0f : spread / static_cast<float>(count - 1);
    const float first = (count <= 1) ? 0.0f : -spread * 0.5f;
    for (int index = 0; index < count; ++index)
    {
        const Matrix turn = Matrix::CreateRotationY(first + step * static_cast<float>(index));
        Bullet bullet;
        bullet.Position = muzzle;
        bullet.Attack = m_Shooting.Attack;
        bullet.Faction = GetFaction();
        bullet.Velocity = Vector3::TransformNormal(forward, turn) * m_Pattern.ProjectileSpeed;
        bullet.RemainingSeconds = m_Pattern.ProjectileLifetimeSeconds;
        bullet.Radius = m_Pattern.ProjectileRadius;
        bullet.StyleIndex = m_ProjectileStyleIndex;
        bullet.Intensity = m_Pattern.ProjectileIntensity;
        m_Bullets.Spawn(bullet);
    }
    m_AIController.OnWaveFired();
}
