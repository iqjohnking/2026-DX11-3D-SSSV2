#include "EnemyRobotRanged.h"

#include <optional>
#include <utility>
#include "BulletManager.h"

using namespace DirectX::SimpleMath;

// ===== 初期化 =====
EnemyRobotRanged::EnemyRobotRanged(ObjectManager& objects, CollisionSystem& collision, std::weak_ptr<CharacterBase> target, std::shared_ptr<ParticleManager> particles)
    : EnemyRobotBase(objects, collision, std::move(particles)),
    m_AIController(*this, GetActionController(), m_Shooting, std::move(target))
{
}

bool EnemyRobotRanged::LoadCharacterData(EnemyRobotData& outData, std::string& error)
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
    outData = std::move(data);
    m_Shooting = std::move(shooting);
    return true;
}

bool EnemyRobotRanged::InitializeVariant(std::string& error)
{
    const std::optional<std::uint32_t> style = BulletManager::GetInstance()->FindStyle(m_Shooting.ProjectileStyle);
    if (!style)
    {
        error = std::string(EnemyRobotDataLoader::kRangedCharacterPath) + ": shooting.projectileStyle \"" +
            m_Shooting.ProjectileStyle + "\" is not in the bullet styles.";
        return false;
    }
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
    const Matrix world = GetTransform().GetWorldMatrix();
    Vector3 forward = Vector3::TransformNormal(Vector3::Forward, world);
    forward.y = 0.0f;
    if (forward.LengthSquared() <= 1.0e-6f) return;
    forward.Normalize();
    const Vector3 muzzle = Vector3::Transform(m_Shooting.MuzzleOffset, world);
    Bullet bullet;
    bullet.Position = muzzle;
    bullet.Attack = m_Shooting.Attack;
    bullet.Faction = GetFaction();
    bullet.Velocity = forward * m_Shooting.ProjectileSpeed;
    bullet.RemainingSeconds = m_Shooting.ProjectileLifetimeSeconds;
    bullet.Radius = m_Shooting.ProjectileRadius;
    bullet.StyleIndex = m_ProjectileStyleIndex;
    bullet.Intensity = m_Shooting.ProjectileIntensity;
    BulletManager::GetInstance()->Spawn(bullet);
}
