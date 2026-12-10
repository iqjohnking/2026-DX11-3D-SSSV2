#include "Object/Character/EnemyRobot/EnemyRobotRanged.h"

#include <cmath>
#include <utility>

#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"
#include "Object/Bullet/BulletManager.h"
#include "Object/Bullet/Definition/BulletPatternLoader.h"

using namespace DirectX::SimpleMath;

// ===== 初期化 =====

// ===== 準備 =====

EnemyRobotRanged::EnemyRobotRanged(std::weak_ptr<CharacterBase> target, bool isFlying)
    : EnemyRobotBase(isFlying ? Variant::Flying : Variant::Ranged), m_ActionController(*this),
    m_AIController(*this, GetActionController(), m_Shooting, m_Pattern, std::move(target))
{
}

// ===== 細部 =====

bool EnemyRobotRanged::InitializeVariant(EnemyRobotData& outData, std::string& error)
{
    EnemyRobotData data;
    EnemyRobotShootingSettings shooting;
    if (!EnemyRobotDataLoader::LoadRangedCharacter(data, shooting, error, IsFlying())) return false;

    BulletPatternSettings pattern;
    if (!BulletPatternLoader::Load(shooting.Pattern, pattern, error))
    {
        const char* path = IsFlying() ? EnemyRobotDataLoader::kFlyingCharacterPath : EnemyRobotDataLoader::kRangedCharacterPath;
        error = std::string(path) + ": shooting.pattern: " + error;
        return false;
    }
    if (!BulletManager::GetInstance()->FindStyle(pattern.BulletStyle))
    {
        error = std::string(BulletPatternLoader::kPath) + ".patterns." + pattern.Name + ".bulletStyle \"" +
            pattern.BulletStyle + "\" is not in the bullet styles.";
        return false;
    }
    outData = std::move(data);
    m_Shooting = std::move(shooting);
    m_Pattern = std::move(pattern);
    return true;
}

void EnemyRobotRanged::UpdateAI(float deltaTime)
{
    m_AIController.Update(deltaTime);
}

void EnemyRobotRanged::OnShootEvent()
{
    // 方位はロボットの正面。浮遊型は標的の高さに合わせ、向き固定なら一波目の仰角も保つ。
    const std::shared_ptr<BulletManager> bullets = BulletManager::GetInstance();
    const std::shared_ptr<BulletType> type = bullets->FindStyle(m_Pattern.BulletStyle);
    const Matrix world = GetWorldMatrix();
    Vector3 forward = Vector3::TransformNormal(Vector3::Forward, world);
    forward.y = 0.0f;
    if (forward.LengthSquared() <= 1.0e-6f) return;

    forward.Normalize();
    const Vector3 muzzle = Vector3::Transform(m_Shooting.MuzzleOffset, world);
    if (IsFlying())
    {
        if (!m_AIController.IsDirectionLocked())
        {
            const std::optional<Vector3> target = m_AIController.FindTargetPosition();
            if (!target) return;

            const Vector3 offset = *target - muzzle;
            const float horizontalDistance = std::hypot(offset.x, offset.z);
            m_ShotPitch = std::atan2(offset.y, horizontalDistance);
        }
        forward *= std::cos(m_ShotPitch);
        forward.y = std::sin(m_ShotPitch);
    }
    // 一波の弾を正面を中心に角度幅へ等間隔で並べる。
    const int count = m_Pattern.Count;
    const float spread = DirectX::XMConvertToRadians(m_Pattern.SpreadDegrees);
    const float step = (count <= 1) ? 0.0f : spread / static_cast<float>(count - 1);
    const float first = (count <= 1) ? 0.0f : -spread * 0.5f;
    for (int index = 0; index < count; ++index)
    {
        const Matrix turn = Matrix::CreateRotationY(first + step * static_cast<float>(index));
        Bullet bullet;
        bullet.Pose.SetWorldPosition(muzzle);
        bullet.Attack = m_Shooting.Attack;
        bullet.Faction = GetFaction();
        bullet.Velocity = Vector3::TransformNormal(forward, turn) * m_Pattern.BulletSpeed;
        bullet.RemainingSeconds = m_Pattern.BulletLifetimeSeconds;
        bullet.Radius = m_Pattern.BulletRadius;
        bullet.Type = type;
        bullet.Intensity = m_Pattern.BulletIntensity;
        bullets->Spawn(bullet);
    }
    m_AIController.OnWaveFired();
}
