#include "Object/Character/Lucian/Equipment/LucianDrone.h"

#include "Graphics/Model/ModelRenderer.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Audio/SoundManager.h"

#include "Collision/CollisionSystem.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/Texture.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Graphics/Model/StaticModel.h"

#include "Graphics/Bullets/BulletRenderer.h"
#include "Object/Bullet/BulletManager.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr const char* kModelPath = "assets/model/DroneSciFi/DroneSciFi.fbx";
    constexpr const char* kM1TexturePath = "assets/model/DroneSciFi/DroneSciFi.01_M1Robot_BaseColor.png";
    constexpr const char* kM2TexturePath = "assets/model/DroneSciFi/DroneSciFi.01_M2Robot_BaseColor.png";
    // モデルの正面を Lucian の前方へ合わせる。
    constexpr float kModelYawOffset = DirectX::XM_PIDIV2;
}

// ===== 準備 =====

LucianDrone::LucianDrone(BulletManager& bullets)
    : m_Bullets(bullets)
{
}

LucianDrone::~LucianDrone() = default;

bool LucianDrone::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    return !cancelled.load() && resources->LoadModel(kModelPath, error) &&
        !cancelled.load() && resources->LoadTexture(kM1TexturePath, error) &&
        !cancelled.load() && resources->LoadTexture(kM2TexturePath, error) &&
        !cancelled.load() && resources->LoadShader("shader/SU_VS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error);
}

bool LucianDrone::Initialize(const LucianDroneSettings& settings, std::string& error)
{
    // 値の範囲は LucianDataLoader が欄位名つきで検査済み。
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    std::shared_ptr<const StaticModel> model = resources->LoadModel(kModelPath, error);
    if (!model) return false;

    std::shared_ptr<const Shader> shader = resources->LoadShader("shader/SU_VS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error);
    if (!shader) return false;

    const int m1Index = model->FindMaterialIndex("M1Robot");
    const int m2Index = model->FindMaterialIndex("M2Robot");
    if (m1Index < 0 || m2Index < 0)
    {
        error = "Drone model is missing M1Robot or M2Robot material.";
        return false;
    }
    // M2 の画像参照は元の FBX にないため、V1 と同じ同梱画像を明示的に使う。
    std::shared_ptr<const Texture> m1Texture = resources->LoadTexture(kM1TexturePath, error);
    if (!m1Texture) return false;

    std::shared_ptr<const Texture> m2Texture = resources->LoadTexture(kM2TexturePath, error);
    if (!m2Texture) return false;

    const Vector3& size = model->GetLocalSize();
    const float diameter = std::max({size.x, size.y, size.z});
    if (!std::isfinite(diameter) || diameter <= 1.0e-6f)
    {
        error = "Drone model bounds are invalid.";
        return false;
    }
    m_Appearance.SetTextureOverride(static_cast<std::size_t>(m1Index), std::move(m1Texture));
    m_Appearance.SetTextureOverride(static_cast<std::size_t>(m2Index), std::move(m2Texture));
    std::shared_ptr<BulletAppearance> appearance;
    if (settings.Shooting.BulletStyle.empty())
    {
        appearance = std::make_shared<BulletAppearance>();
        if (!BulletRenderer::CreateSphere(*appearance, settings.Shooting.BulletDiffuse, settings.Shooting.BulletEmission, error)) return false;
    }
    else
    {
        const std::shared_ptr<BulletType> style = m_Bullets.FindStyle(settings.Shooting.BulletStyle);
        if (!style)
        {
            error = "lucian.json.drone.shooting.bulletStyle: unknown style " + settings.Shooting.BulletStyle;
            return false;
        }
        appearance = style->Appearance;
    }

    std::shared_ptr<ParticleEffect> bulletHitEffect;
    if (!settings.Shooting.HitEffect.empty())
    {
        bulletHitEffect = ParticleEffectLoader::Create(settings.Shooting.HitEffect, error);
        if (!bulletHitEffect) return false;
    }

    std::unique_ptr<ParticleEffect> muzzleEffect;
    if (!settings.Shooting.MuzzleEffect.empty())
    {
        muzzleEffect = ParticleEffectLoader::Create(settings.Shooting.MuzzleEffect, error);
        if (!muzzleEffect) return false;
    }

    m_BulletType = std::make_shared<BulletType>();
    m_BulletType->Appearance = std::move(appearance);
    m_BulletType->HitSound = "DroneHit";
    m_BulletType->HitEffect = std::move(bulletHitEffect);
    m_MuzzleEffect = std::move(muzzleEffect);
    m_SecondsUntilNextShot = 0.0f;
    m_IsContinuousFireEnabled = false;
    m_Settings = settings;
    m_OrbitDirection2D = Vector3::Zero;
    m_HandPose = std::make_shared<TransformNode>();
    m_Pose.SetParent(nullptr);
    Transform local;
    local.SetScale(Vector3(m_Settings.DisplayDiameter / diameter));
    m_Pose.SetLocalTransform(local);
    m_Model = std::move(model);
    m_Shader = std::move(shader);
    m_IsTransformInitialized = false;
    m_IsCatchUpActive = false;
    m_IsInHand = false;
    return true;
}

void LucianDrone::SetSpawnPositionAboveHead(const Vector3& headPosition)
{
    const Vector3 spawnPosition = headPosition + Vector3::Up * m_Settings.DisplayDiameter;
    m_Pose.SetWorldPosition(ClampToWall(headPosition, spawnPosition));
}

void LucianDrone::SnapToFollowPosition(const Vector3& characterPosition, float characterYaw)
{
    m_IsCatchUpActive = false;
    const Vector3 targetPosition = UpdateFollowTarget(characterPosition, Vector3::Zero, characterYaw, 0.0f);
    m_Pose.SetWorldPosition(targetPosition);
}

// ===== 毎フレーム =====

void LucianDrone::Update(const Vector3& characterPosition, const Vector3& characterVelocity,
    float characterYaw, float deltaTime, const Vector3* aimPosition)
{
    if (m_IsGrabbing && m_IsTransformInitialized)
    {
        // 掴みから戻る時は、いまいる側の後方へ戻し、主役の体を横切らない。
        const Vector3 right = Vector3::TransformNormal(Vector3::UnitX, Matrix::CreateRotationY(characterYaw));
        m_Side = ((GetWorldPosition() - characterPosition).Dot(right) >= 0.0f) ? 1.0f : -1.0f;
        m_SideBlend = m_Side;
    }
    m_Pose.SetParentKeepingWorld(nullptr);
    m_IsGrabbing = false;
    m_IsInHand = false;
    m_OrbitDirection2D = Vector3::Zero;
    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    UpdateSide(characterPosition, characterYaw, safeDeltaTime, aimPosition);
    const Vector3 currentPosition = GetWorldPosition();
    Vector3 position = currentPosition;
    if (m_IsTransformInitialized)
    {
        const Vector3 targetPosition = UpdateFollowTarget(characterPosition, characterVelocity, characterYaw, safeDeltaTime);
        const float catchUpDistance = m_Settings.CatchUpDistance;
        if (catchUpDistance > 0.0f && Vector3::Distance(currentPosition, characterPosition) > catchUpDistance)
        {
            m_IsCatchUpActive = true;
        }

        const float followSpeed = GetCurrentFollowSpeed();
        if (m_IsCatchUpActive)
        {
            // 追従先には壁よけを残し、そこに届くまでは移動経路だけを調べない。
            const Vector3 toTarget = targetPosition - currentPosition;
            const float distance = toTarget.Length();
            const float step = std::max(distance, catchUpDistance) * followSpeed * safeDeltaTime;
            if (distance <= step)
            {
                position = targetPosition;
                m_IsCatchUpActive = false;
            }
            else
            {
                position = currentPosition + toTarget * (step / distance);
            }
        }
        else
        {
            const float positionBlend = 1.0f - std::exp(-followSpeed * safeDeltaTime);
            const Vector3 nextPosition = Vector3::Lerp(currentPosition, targetPosition, positionBlend);
            position = ClampToWall(currentPosition, nextPosition);
        }
    }
    UpdatePose(position, characterYaw, deltaTime, aimPosition);
}

void LucianDrone::Update2D(const Vector3& characterPosition, const Vector3& direction,
    const Vector3& planeNormal, float deltaTime, const Vector3& aimPosition)
{
    m_Pose.SetParentKeepingWorld(nullptr);
    m_IsGrabbing = false;
    m_IsInHand = false;
    m_IsCatchUpActive = false;
    Vector3 desiredOrbitDirection = direction - planeNormal * direction.Dot(planeNormal);
    if (desiredOrbitDirection.LengthSquared() <= 1.0e-6f) return;

    desiredOrbitDirection.Normalize();
    const Vector3 center = GetOrbitCenter2D(characterPosition);
    Vector3 currentOrbitDirection = m_OrbitDirection2D - planeNormal * m_OrbitDirection2D.Dot(planeNormal);
    if (currentOrbitDirection.LengthSquared() <= 1.0e-6f && m_IsTransformInitialized)
    {
        // 待機の追従から環軌道へ出る時は、いまいる方向から回り始める。
        const Vector3 fromCenter = GetWorldPosition() - center;
        currentOrbitDirection = fromCenter - planeNormal * fromCenter.Dot(planeNormal);
    }
    if (currentOrbitDirection.LengthSquared() <= 1.0e-6f)
    {
        currentOrbitDirection = desiredOrbitDirection;
    }
    else
    {
        currentOrbitDirection.Normalize();
    }
    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    const float angle = std::atan2(planeNormal.Dot(currentOrbitDirection.Cross(desiredOrbitDirection)), currentOrbitDirection.Dot(desiredOrbitDirection));
    // 座標の Lerp では内側へ縮むため、平面の角度だけを動かす。指数補間の尾を残さないよう等角速度で回る。
    const float maxStep = DirectX::XMConvertToRadians(m_Settings.OrbitAngularSpeed2D) * safeDeltaTime;
    m_OrbitDirection2D = Vector3::TransformNormal(currentOrbitDirection,
        Matrix::CreateFromAxisAngle(planeNormal, std::clamp(angle, -maxStep, maxStep)));
    m_OrbitDirection2D.Normalize();
    // 右スティックが壁へ向いても、環軌道の中心から見た壁の手前に止める。
    const Vector3 targetPosition = ClampToWall(center,
        center + m_OrbitDirection2D * m_Settings.OrbitDistance2D + UpdateHover(safeDeltaTime));
    // 待機位置から瞬間移動せず、射撃時の身側寄せと同じ速さで環軌道へ飛ぶ。
    Vector3 position = targetPosition;
    if (m_IsTransformInitialized)
    {
        const Vector3 currentPosition = GetWorldPosition();
        const float positionBlend = 1.0f - std::exp(-m_Settings.FireFollowSpeed * safeDeltaTime);
        const Vector3 nextPosition = Vector3::Lerp(currentPosition, targetPosition, positionBlend);
        position = ClampToWall(currentPosition, nextPosition);
    }
    const float yaw = std::atan2(-desiredOrbitDirection.x, -desiredOrbitDirection.z);
    UpdatePose(position, yaw, deltaTime, &aimPosition);
    // 2D の右スティックは直接の照準なので、機首は補間せず常に照準点へ向ける。
    float aimYaw = 0.0f;
    float aimRoll = 0.0f;
    if (GetAimRotation(aimPosition, aimYaw, aimRoll))
    {
        SetLocalRotation({0.0f, aimYaw, aimRoll});
    }
}

void LucianDrone::UpdateGrab(const Vector3& handPosition, const Vector3& handOffset, float characterYaw, float deltaTime, const Vector3* aimPosition)
{
    m_IsGrabbing = true;
    m_IsCatchUpActive = false;
    m_OrbitDirection2D = Vector3::Zero;
    const Matrix handWorld = Matrix::CreateRotationY(characterYaw) * Matrix::CreateTranslation(handPosition);
    const Vector3 targetPosition = Vector3::Transform(handOffset, handWorld);
    Vector3 position = m_IsTransformInitialized ? GetWorldPosition() : targetPosition;
    if (!m_IsInHand)
    {
        // 手はアニメーションで動き続けるため、毎フレーム現在の手の位置へ向かう。
        const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
        const Vector3 toTarget = targetPosition - position;
        const float distance = toTarget.Length();
        const float step = m_Settings.GrabSpeed * safeDeltaTime;
        position = (distance <= step || distance <= 1.0e-6f) ? targetPosition : position + toTarget * (step / distance);
        m_IsInHand = Vector3::Distance(position, targetPosition) <= m_Settings.GrabDistance;
        // 手に届いた瞬間だけ、扣上がる音を鳴らす。
        const std::shared_ptr<SoundManager> sounds = m_IsInHand ? SoundManager::GetInstance() : nullptr;
        if (sounds)
        {
            sounds->PlayOneShot("DroneLatch");
        }
    }
    if (m_IsInHand)
    {
        m_HandPose->SetLocalPosition(handPosition);
        m_Pose.SetParent(m_HandPose);
        position = targetPosition;
    }
    UpdatePose(position, characterYaw, deltaTime, aimPosition);
}

void LucianDrone::UpdateShooting(CharacterFaction faction, float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) return;

    if (m_SecondsUntilNextShot > 0.0f)
    {
        m_SecondsUntilNextShot -= deltaTime;
    }
    if (!m_IsContinuousFireEnabled)
    {
        m_SecondsUntilNextShot = std::max(0.0f, m_SecondsUntilNextShot);
        return;
    }
    if (m_SecondsUntilNextShot > 0.0f) return;

    Fire(faction);
    // 通常の端数は保持し、長い停止後も一度に大量の弾を補充しない。
    m_SecondsUntilNextShot = std::max(0.0f, m_SecondsUntilNextShot + m_Settings.Shooting.IntervalSeconds);
}

void LucianDrone::Draw(const AlphaDitherParams& alphaDither, float cameraOpacity, const Matrix& visualOffset)
{
    if (!m_Model || !m_Shader || !m_IsTransformInitialized) return;

    ModelDrawSettings settings;
    settings.AlphaDither = alphaDither;
    settings.CameraOpacity = cameraOpacity;
    settings.IsTextureColorUsed = true;
    ModelRenderer::Draw(*m_Model, *m_Shader, GetWorldMatrix() * visualOffset, m_Appearance, settings);
}

void LucianDrone::DrawShadow(const Matrix& visualOffset)
{
    if (!m_Model || !m_Shader || !m_IsTransformInitialized) return;

    ModelRenderer::DrawShadow(*m_Model, *m_Shader, GetWorldMatrix() * visualOffset);
}

// ===== 細部 =====

// ----- 射撃 -----

void LucianDrone::Fire(CharacterFaction faction)
{
    if (!m_IsTransformInitialized || !m_BulletType) return;

    const std::optional<Vector3> aimDirection = AimMuzzle();
    if (!aimDirection) return;

    const LucianDroneShootingSettings& shooting = m_Settings.Shooting;
    const Vector3& direction = *aimDirection;
    const Vector3 muzzle = GetMuzzlePosition();
    Bullet bullet;
    bullet.Type = m_BulletType;
    bullet.CameraInteraction = shooting.CameraInteraction;
    bullet.Pose.SetWorldPosition(muzzle);
    bullet.Velocity = direction * shooting.BulletSpeed;
    bullet.RemainingSeconds = shooting.BulletLifetimeSeconds;
    bullet.Radius = shooting.BulletRadius;
    bullet.Attack = shooting.Attack;
    bullet.Faction = faction;
    if (!m_Bullets.Spawn(bullet)) return;
    if (m_MuzzleEffect)
    {
        m_MuzzleEffect->SetDirection(direction);
        m_MuzzleEffect->EmitAt(muzzle);
    }
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->PlayOneShot("DroneFire");
    }
}

bool LucianDrone::TryToggleContinuousFire()
{
    if (!m_IsTransformInitialized || !m_BulletType) return false;

    m_IsContinuousFireEnabled = !m_IsContinuousFireEnabled;
    return true;
}

std::optional<Vector3> LucianDrone::AimMuzzle()
{
    // 撃つ瞬間に機体を照準へ向け直し、弾と砲口の向きを揃える。
    float aimYaw = 0.0f;
    float aimRoll = 0.0f;
    if (m_AimPosition && GetAimRotation(*m_AimPosition, aimYaw, aimRoll))
    {
        SetLocalRotation({0.0f, aimYaw, aimRoll});
    }
    const Vector3 muzzle = GetMuzzlePosition();
    float hitT = 1.0f;
    // 発射口だけが壁の反対側に出ても、壁越しに生成しない。
    if (CollisionSystem::GetInstance()->RaycastStage({GetWorldPosition(), muzzle}, hitT)) return std::nullopt;

    // 照準があれば実際の砲口から照準点へ、なければ砲口の向き（素材の +X）へ撃つ。
    const Vector3 rotation = m_Pose.GetLocalTransform().GetRotation();
    Vector3 direction = m_AimPosition ? *m_AimPosition - muzzle :
        Vector3::TransformNormal(Vector3::UnitX, Matrix::CreateFromYawPitchRoll(rotation.y, rotation.x, rotation.z));
    if (direction.LengthSquared() <= 1.0e-6f) return std::nullopt;

    direction.Normalize();
    return direction;
}

Vector3 LucianDrone::GetMuzzlePosition() const
{
    const Vector3 rotation = m_Pose.GetLocalTransform().GetRotation();
    return GetWorldPosition() + Vector3::TransformNormal(m_Settings.Shooting.MuzzleOffset,
        Matrix::CreateFromYawPitchRoll(rotation.y, rotation.x, rotation.z));
}

// ----- 位置と向きの問い合わせ -----

Matrix LucianDrone::GetWorldMatrix() const
{
    return m_Pose.GetWorldMatrix();
}

Vector3 LucianDrone::GetWorldPosition() const
{
    return m_Pose.GetWorldPosition();
}

void LucianDrone::SetLocalRotation(const Vector3& rotation)
{
    Transform local = m_Pose.GetLocalTransform();
    local.SetRotation(rotation);
    m_Pose.SetLocalTransform(local);
}

Vector3 LucianDrone::GetOrbitCenter2D(const Vector3& characterPosition) const
{
    return characterPosition + Vector3::Up * m_Settings.OrbitHeight2D;
}

// ----- 追従と向きの計算（Update・Update2D・UpdateGrab から） -----

void LucianDrone::UpdatePose(const Vector3& targetPosition, float facingYaw, float deltaTime,
    const Vector3* aimPosition)
{
    float targetYaw = facingYaw + kModelYawOffset;
    if (!m_IsTransformInitialized)
    {
        m_Pose.SetWorldPosition(targetPosition);
        SetLocalRotation({0.0f, targetYaw, 0.0f});
        m_IsTransformInitialized = true;
        return;
    }
    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    const float rotationBlend = 1.0f - std::exp(-m_Settings.RotationSpeed * safeDeltaTime);
    m_Pose.SetWorldPosition(targetPosition);
    m_AimPosition = aimPosition ? std::optional<Vector3>(*aimPosition) : std::nullopt;
    float targetRoll = 0.0f;
    if (aimPosition) GetAimRotation(*aimPosition, targetYaw, targetRoll);
    const Vector3 rotation = m_Pose.GetLocalTransform().GetRotation();
    SetLocalRotation({0.0f,
        rotation.y + std::remainder(targetYaw - rotation.y, DirectX::XM_2PI) * rotationBlend,
        rotation.z + (targetRoll - rotation.z) * rotationBlend});
}

bool LucianDrone::GetAimRotation(const Vector3& aimPosition, float& yaw, float& roll) const
{
    const Vector3 direction = aimPosition - GetWorldPosition();
    if (direction.LengthSquared() <= 1.0e-6f) return false;

    // 素材の正面は +X。上下の狙いはローカル Z 回転で合わせる。
    const float horizontal = std::hypot(direction.x, direction.z);
    yaw = (horizontal > 1.0e-6f) ? std::atan2(-direction.z, direction.x) : m_Pose.GetLocalTransform().GetRotation().y;
    roll = std::atan2(direction.y, horizontal);
    return true;
}

void LucianDrone::UpdateSide(const Vector3& characterPosition, float characterYaw, float deltaTime, const Vector3* aimPosition)
{
    // 遮蔽された側は選ばない。両側とも空いていれば、主役から照準点への線から遠い側を選ぶ。
    const auto isBlocked = [&](const Vector3& position)
    {
        Vector3 origin = characterPosition;
        origin.y = position.y;
        float hitT = 1.0f;
        return CollisionSystem::GetInstance()->RaycastStage({origin, position}, hitT);
    };
    const auto distanceFromAimLine = [&](const Vector3& position)
    {
        if (!aimPosition) return 0.0f;
        Vector3 direction = *aimPosition - characterPosition;
        direction.Normalize();
        const Vector3 offset = position - characterPosition;
        return (offset - direction * offset.Dot(direction)).Length();
    };
    const Vector3 current = GetFollowPosition(characterPosition, characterYaw, m_Side);
    const Vector3 other = GetFollowPosition(characterPosition, characterYaw, -m_Side);
    m_SideSwitchCooldown = std::max(m_SideSwitchCooldown - deltaTime, 0.0f);
    const bool isOtherBlocked = isBlocked(other);
    const bool isForced = !isOtherBlocked && isBlocked(current);
    const bool isBetter = !isOtherBlocked && m_SideSwitchCooldown <= 0.0f &&
        distanceFromAimLine(other) > distanceFromAimLine(current) + m_Settings.SideSwitchMargin;
    if (isForced || isBetter)
    {
        m_Side = -m_Side;
        m_SideSwitchCooldown = m_Settings.SideSwitchCooldownSeconds;
    }
    if (!m_IsTransformInitialized)
    {
        m_SideBlend = m_Side;
        return;
    }
    m_SideBlend += (m_Side - m_SideBlend) * (1.0f - std::exp(-GetCurrentFollowSpeed() * deltaTime));
}

Vector3 LucianDrone::UpdateFollowTarget(const Vector3& characterPosition, const Vector3& characterVelocity,
    float characterYaw, float deltaTime)
{
    Vector3 targetPosition = GetFollowPosition(characterPosition, characterYaw, m_SideBlend) + UpdateHover(deltaTime);
    // 等速移動での遅れ v/k を FollowLead の割合だけ先回りで打ち消す。水平だけにし、跳躍と落下の高さの遅れは残す。
    const float followSpeed = GetCurrentFollowSpeed();
    if (followSpeed > 0.0f)
    {
        targetPosition += Vector3(characterVelocity.x, 0.0f, characterVelocity.z) * (m_Settings.FollowLead / followSpeed);
    }
    // 実際の位置は追従の補間で滑らかに寄る。
    Vector3 origin = characterPosition;
    origin.y = targetPosition.y;
    return ClampToWall(origin, targetPosition);
}

Vector3 LucianDrone::ClampToWall(const Vector3& origin, const Vector3& targetPosition) const
{
    const Vector3 toTarget = targetPosition - origin;
    const float targetDistance = toTarget.Length();
    if (targetDistance <= 1.0e-6f) return targetPosition;

    // 中心だけでなく機体の半径ぶん先まで調べ、目標点が壁や床の手前ぎりぎりでも機体がめり込まないようにする。
    const float radius = m_Settings.DisplayDiameter * 0.5f;
    const float rayDistance = targetDistance + radius;
    float hitT = 1.0f;
    if (!CollisionSystem::GetInstance()->RaycastStage({origin, origin + toTarget * (rayDistance / targetDistance)}, hitT)) return targetPosition;

    const float safeDistance = std::clamp(rayDistance * hitT - radius, 0.0f, targetDistance);
    return origin + toTarget * (safeDistance / targetDistance);
}

Vector3 LucianDrone::UpdateHover(float deltaTime)
{
    const float targetWeight = (m_IsHoverEnabled && !m_IsContinuousFireEnabled) ? 1.0f : 0.0f;
    m_HoverWeight += (targetWeight - m_HoverWeight) * (1.0f - std::exp(-GetCurrentFollowSpeed() * deltaTime));
    // 長時間でも精度を落とさないよう、一周ごとに戻す。
    const float period = (m_Settings.HoverFrequency > 0.0f) ? 1.0f / m_Settings.HoverFrequency : 1.0f;
    m_HoverSeconds = std::fmod(m_HoverSeconds + deltaTime, period);
    const float wave = std::sin(DirectX::XM_2PI * m_HoverSeconds / period);
    return Vector3::Up * (m_Settings.HoverAmplitude * m_HoverWeight * wave);
}

Vector3 LucianDrone::GetFollowPosition(const Vector3& characterPosition, float characterYaw, float side) const
{
    // 水平は主角の背後を中心にした円弧。side が +1 から -1 へ動くと、正後方を通って反対側へ回り込む。
    const Vector3& offset = m_IsContinuousFireEnabled ? m_Settings.FireOffset : m_Settings.Offset;
    const float radius = std::hypot(offset.x, offset.z);
    const float angle = std::atan2(std::abs(offset.x), offset.z) * side;
    const Vector3 local{radius * std::sin(angle), offset.y, radius * std::cos(angle)};
    return characterPosition + Vector3::TransformNormal(local, Matrix::CreateRotationY(characterYaw));
}
