#include "Object/Character/EnemyRobot/EnemyRobotRanged.h"

#include <cmath>
#include <utility>

#include "Object/Character/EnemyRobot/AI/EnemyRobotFlyingAIController.h"
#include "Object/Character/EnemyRobot/AI/EnemyRobotRangedAIController.h"
#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"
#include "Object/Bullet/BulletManager.h"
#include "Object/Bullet/Definition/BulletPatternLoader.h"

using namespace DirectX::SimpleMath;

// ===== 初期化 =====

// ===== 準備 =====

EnemyRobotRanged::EnemyRobotRanged(std::weak_ptr<CharacterBase> target, BulletManager& bullets, bool isFlying)
    : EnemyRobotBase(isFlying ? Variant::Flying : Variant::Ranged), m_Bullets(bullets), m_ActionController(*this)
{
    if (isFlying)
    {
        m_AIController = std::make_unique<EnemyRobotFlyingAIController>(*this, m_ActionController, m_Shooting, m_Pattern, std::move(target));
    }
    else
    {
        m_AIController = std::make_unique<EnemyRobotRangedAIController>(*this, m_ActionController, m_Shooting, m_Pattern, std::move(target));
    }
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
    if (!m_Bullets.FindStyle(pattern.BulletStyle))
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
    m_AIController->Update(deltaTime);
    if (m_AIController->ConsumeTimedShot())
    {
        FireWave();
    }
}

void EnemyRobotRanged::OnShootEvent()
{
    if (m_Pattern.IntervalMaxSeconds <= 0.0f)
    {
        FireWave();
    }
}

std::optional<float> EnemyRobotRanged::GetAimPitch() const
{
    if (!m_AIController->IsShooting()) return std::nullopt;

    const std::optional<Vector3> target = m_AIController->FindTargetPosition();
    if (!target) return std::nullopt;

    // 銃口の高さから標的を見る角度。
    const Vector3 offset = *target - GetWorldPosition() - Vector3(0.0f, m_Shooting.MuzzleOffset.y, 0.0f);
    return std::atan2(offset.y, std::hypot(offset.x, offset.z));
}

void EnemyRobotRanged::FireWave()
{
    // 方位はロボットの正面。浮遊型は標的の高さに合わせ、向き固定なら一波目の仰角も保つ。
    const std::shared_ptr<BulletType> type = m_Bullets.FindStyle(m_Pattern.BulletStyle);
    const Matrix world = GetWorldMatrix();
    Vector3 forward = Vector3::TransformNormal(Vector3::Forward, world);
    forward.y = 0.0f;
    if (forward.LengthSquared() <= 1.0e-6f) return;

    forward.Normalize();
    // 銃口は機体の傾きに追従する。弾の方位は傾きによらず正面。
    Vector3 muzzleOffset = m_Shooting.MuzzleOffset;
    if (IsFlying())
    {
        muzzleOffset.x = m_IsOtherArm ? -muzzleOffset.x : muzzleOffset.x;
        m_IsOtherArm = !m_IsOtherArm;
    }
    Vector3 muzzle = Vector3::Transform(muzzleOffset, GetTiltLocal() * world);
    // 標的が軌道の区域にいて自分も軌道の近くなら、側面視に合わせて弾を軌道の面へ収め、扇を上下に開く。
    bool isRailShot = false;
    if (const std::shared_ptr<CharacterBase> target = m_AIController->GetTarget())
    {
        // 軌道の区域の幅の半分。これより離れた敵は通常の撃ち方にする。
        constexpr float kMaxRailOffset = 1.75f;
        const CharacterMovementComponent& rail = target->GetMovement();
        const Vector3 position = GetWorldPosition();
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
    if (IsFlying())
    {
        if (!m_AIController->IsDirectionLocked())
        {
            const std::optional<Vector3> target = m_AIController->FindTargetPosition();
            if (!target) return;

            const Vector3 offset = *target - muzzle;
            const float horizontalDistance = std::hypot(offset.x, offset.z);
            m_ShotPitch = std::atan2(offset.y, horizontalDistance);
        }
    }
    // 一波の弾を正面を中心に角度幅へ等間隔で並べる。
    const int count = m_Pattern.Count;
    const float spread = DirectX::XMConvertToRadians(m_Pattern.SpreadDegrees);
    const float step = (count <= 1) ? 0.0f : spread / static_cast<float>(count - 1);
    const float first = (count <= 1) ? 0.0f : -spread * 0.5f;
    for (int index = 0; index < count; ++index)
    {
        const float angle = first + step * static_cast<float>(index);
        // 地上型の m_ShotPitch は常に 0。
        const float pitch = m_ShotPitch + (isRailShot ? angle : 0.0f);
        Vector3 direction = forward * std::cos(pitch);
        direction.y = std::sin(pitch);
        const Matrix turn = Matrix::CreateRotationY(isRailShot ? 0.0f : angle);
        Bullet bullet;
        bullet.Pose.SetWorldPosition(muzzle);
        bullet.Attack = m_Shooting.Attack;
        bullet.Faction = GetFaction();
        bullet.Velocity = Vector3::TransformNormal(direction, turn) * m_Pattern.BulletSpeed;
        bullet.RemainingSeconds = m_Pattern.BulletLifetimeSeconds;
        bullet.Radius = m_Pattern.BulletRadius;
        bullet.Type = type;
        bullet.Intensity = m_Pattern.BulletIntensity;
        m_Bullets.Spawn(bullet);
    }
    m_AIController->OnWaveFired();
}
