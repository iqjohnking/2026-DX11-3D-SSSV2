#include "Object/Character/Lucian/Equipment/LucianDrone.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Audio/SoundManager.h"

#include "Collision/CollisionSystem.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/Texture.h"
#include "Graphics/Model/SphereMesh.h"
#include "Graphics/Model/StaticModel.h"

#include "Object/ObjectManager.h"
#include "Object/Projectile/DroneProjectile.h"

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

bool LucianDrone::Initialize(const LucianDroneSettings& settings, std::string& error)
{
    if (!std::isfinite(settings.FollowSpeed) || settings.FollowSpeed < 0.0f ||
        !std::isfinite(settings.FireFollowSpeed) || settings.FireFollowSpeed < 0.0f ||
        !std::isfinite(settings.RotationSpeed) || settings.RotationSpeed < 0.0f ||
        !std::isfinite(settings.DisplayDiameter) || settings.DisplayDiameter <= 0.0f)
    {
        error = "Lucian drone follow speeds must not be negative and the display diameter must be positive.";
        return false;
    }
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
    // 敵の球形弾と同じ生成手順。全弾で共有し、発射時には GPU 資源を作らない。
    SphereMesh sphere;
    if (!sphere.Create(1.0f))
    {
        error = "Failed to create the drone projectile sphere.";
        return false;
    }
    std::shared_ptr<Texture> texture = std::make_shared<Texture>();
    if (!texture->CreateWhite())
    {
        error = "Failed to create the drone projectile texture.";
        return false;
    }
    ModelData source;
    ModelMeshData mesh;
    mesh.Name = "DroneProjectile";
    mesh.Vertices = sphere.GetVertices();
    mesh.Indices = sphere.GetIndices();
    source.Meshes.push_back(std::move(mesh));
    ModelMaterialData material;
    const Vector3& diffuse = settings.Shooting.ProjectileDiffuse;
    const Vector3& emission = settings.Shooting.ProjectileEmission;
    material.Parameters.Diffuse = Color(diffuse.x, diffuse.y, diffuse.z, 1.0f);
    material.Parameters.Emission = Color(emission.x, emission.y, emission.z, 1.0f);
    source.Materials.push_back(material);
    std::shared_ptr<StaticModel> projectileModel = std::make_shared<StaticModel>();
    if (!projectileModel->Create(source, {texture}, error)) return false;

    m_ProjectileModel = std::move(projectileModel);
    m_ProjectileShader = shader;
    m_AimPosition.reset();
    m_SecondsUntilNextShot = 0.0f;
    m_IsContinuousFireEnabled = false;
    m_Settings = settings;
    m_OrbitDirection2D = Vector3::Zero;
    m_Transform.SetScale(Vector3(m_Settings.DisplayDiameter / diameter));
    m_Model = std::move(model);
    m_Shader = std::move(shader);
    m_IsTransformInitialized = false;
    m_IsInHand = false;
    return true;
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

void LucianDrone::Update(const Vector3& characterPosition, float characterYaw, float deltaTime,
    const Vector3* aimPosition, float side)
{
    m_IsInHand = false;
    m_OrbitDirection2D = Vector3::Zero;
    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    m_SideBlend += (side - m_SideBlend) * (1.0f - std::exp(-GetCurrentFollowSpeed() * safeDeltaTime));
    UpdatePose(GetFollowPosition(characterPosition, characterYaw, m_SideBlend), characterYaw, deltaTime, aimPosition, true);
}

Vector3 LucianDrone::GetOrbitCenter2D(const Vector3& characterPosition) const
{
    return characterPosition + Vector3::Up * m_Settings.OrbitHeight2D;
}

void LucianDrone::UpdateGrab(const Vector3& handPosition, float characterYaw, float deltaTime, const Vector3* aimPosition)
{
    m_OrbitDirection2D = Vector3::Zero;
    const Vector3 targetPosition = handPosition + Vector3::TransformNormal(m_Settings.HandOffset, Matrix::CreateRotationY(characterYaw));
    Vector3 position = m_IsTransformInitialized ? m_Transform.GetPosition() : targetPosition;
    if (!m_IsInHand)
    {
        // 手はアニメーションで動き続けるため、毎フレーム現在の手の位置へ向かう。
        const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
        const Vector3 toTarget = targetPosition - position;
        const float distance = toTarget.Length();
        const float step = m_Settings.GrabSpeed * safeDeltaTime;
        position = (distance <= step || distance <= 1.0e-6f) ? targetPosition : position + toTarget * (step / distance);
        m_IsInHand = Vector3::Distance(position, targetPosition) <= m_Settings.GrabDistance;
    }
    if (m_IsInHand)
    {
        position = targetPosition;
    }
    UpdatePose(position, characterYaw, deltaTime, aimPosition, false);
}

void LucianDrone::Update2D(const Vector3& characterPosition, const Vector3& direction,
    const Vector3& planeNormal, float deltaTime, const Vector3& aimPosition)
{
    m_IsInHand = false;
    Vector3 desiredOrbitDirection = direction - planeNormal * direction.Dot(planeNormal);
    if (desiredOrbitDirection.LengthSquared() <= 1.0e-6f) return;

    desiredOrbitDirection.Normalize();
    Vector3 currentOrbitDirection = m_OrbitDirection2D - planeNormal * m_OrbitDirection2D.Dot(planeNormal);
    if (currentOrbitDirection.LengthSquared() <= 1.0e-6f)
    {
        currentOrbitDirection = desiredOrbitDirection;
    }
    else
    {
        currentOrbitDirection.Normalize();
    }
    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    const float blend = 1.0f - std::exp(-m_Settings.FollowSpeed * safeDeltaTime);
    const float angle = std::atan2(planeNormal.Dot(currentOrbitDirection.Cross(desiredOrbitDirection)), currentOrbitDirection.Dot(desiredOrbitDirection));
    // 座標の Lerp では内側へ縮むため、平面の角度だけを補間する。
    m_OrbitDirection2D = Vector3::TransformNormal(currentOrbitDirection, Matrix::CreateFromAxisAngle(planeNormal, angle * blend));
    m_OrbitDirection2D.Normalize();
    const Vector3 targetPosition = GetOrbitCenter2D(characterPosition) + m_OrbitDirection2D * m_Settings.OrbitDistance2D;
    const float yaw = std::atan2(-desiredOrbitDirection.x, -desiredOrbitDirection.z);
    UpdatePose(targetPosition, yaw, deltaTime, &aimPosition, false);
}

void LucianDrone::UpdatePose(const Vector3& targetPosition, float facingYaw, float deltaTime,
    const Vector3* aimPosition, bool isFollowPosition)
{
    m_AimPosition = aimPosition ? std::optional<Vector3>(*aimPosition) : std::nullopt;
    float targetYaw = facingYaw + kModelYawOffset;
    if (!m_IsTransformInitialized)
    {
        m_Transform.SetPosition(targetPosition);
        m_Transform.SetRotation({0.0f, targetYaw, 0.0f});
        m_IsTransformInitialized = true;
        return;
    }
    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    const float positionBlend = 1.0f - std::exp(-GetCurrentFollowSpeed() * safeDeltaTime);
    const float rotationBlend = 1.0f - std::exp(-m_Settings.RotationSpeed * safeDeltaTime);
    m_Transform.SetPosition(isFollowPosition ? Vector3::Lerp(m_Transform.GetPosition(), targetPosition, positionBlend) : targetPosition);
    float targetRoll = 0.0f;
    if (aimPosition)
    {
        const Vector3 direction = *aimPosition - m_Transform.GetPosition();
        const float horizontal = std::hypot(direction.x, direction.z);
        if (direction.LengthSquared() > 1.0e-6f)
        {
            // 素材の正面は +X。上下の狙いはローカル Z 回転で合わせる。
            targetYaw = (horizontal > 1.0e-6f) ? std::atan2(-direction.z, direction.x) :
                m_Transform.GetRotation().y;
            targetRoll = std::atan2(direction.y, horizontal);
        }
    }
    const Vector3 rotation = m_Transform.GetRotation();
    m_Transform.SetRotation({0.0f,
        rotation.y + std::remainder(targetYaw - rotation.y, DirectX::XM_2PI) * rotationBlend,
        rotation.z + (targetRoll - rotation.z) * rotationBlend});
}

void LucianDrone::Fire(ObjectManager& objects)
{
    if (!m_IsTransformInitialized || !m_ProjectileModel || !m_ProjectileShader) return;

    const LucianDroneShootingSettings& shooting = m_Settings.Shooting;
    const Vector3 rotation = m_Transform.GetRotation();
    const Matrix orientation = Matrix::CreateFromYawPitchRoll(rotation.y, rotation.x, rotation.z);
    const Vector3 muzzle = m_Transform.GetPosition() + Vector3::TransformNormal(shooting.MuzzleOffset, orientation);
    const std::shared_ptr<CollisionSystem> collision = CollisionSystem::GetInstance();
    if (!collision) return;

    float hitT = 1.0f;
    // 発射口だけが壁の反対側に出ても、壁越しに生成しない。
    if (collision->RaycastStage({m_Transform.GetPosition(), muzzle}, hitT)) return;

    Vector3 direction = m_AimPosition ? *m_AimPosition - muzzle : Vector3::TransformNormal(Vector3::UnitX, orientation);
    if (direction.LengthSquared() <= 1.0e-6f) return;

    direction.Normalize();
    std::shared_ptr<DroneProjectile> projectile = std::make_shared<DroneProjectile>(m_ProjectileModel, m_ProjectileShader,
        shooting.ProjectileRadius, shooting.Attack, shooting.CameraInteraction);
    projectile->Fire(muzzle, direction * shooting.ProjectileSpeed, shooting.ProjectileLifetimeSeconds);
    objects.Add(projectile);
    if (const std::shared_ptr<SoundManager> sounds = SoundManager::GetInstance())
    {
        sounds->PlayOneShot("DroneFire");
    }
}

bool LucianDrone::TryToggleContinuousFire()
{
    if (!m_IsTransformInitialized || !m_ProjectileModel || !m_ProjectileShader) return false;

    m_IsContinuousFireEnabled = !m_IsContinuousFireEnabled;
    return true;
}

bool LucianDrone::TryFireProgram(ObjectManager& objects)
{
    (void)objects;
    // 未実装。冷却を確認し、Program 弾をシーンの集合へ渡す。
    return false;
}

void LucianDrone::UpdateShooting(ObjectManager& objects, float deltaTime)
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

    Fire(objects);
    // 通常の端数は保持し、長い停止後も一度に大量の弾を補充しない。
    m_SecondsUntilNextShot = std::max(0.0f, m_SecondsUntilNextShot + m_Settings.Shooting.IntervalSeconds);
}

void LucianDrone::Draw(const AlphaDitherParams& alphaDither, float cameraOpacity, const Matrix& visualOffset)
{
    if (!m_Model || !m_Shader || !m_IsTransformInitialized) return;

    m_Shader->SetGpu();
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    renderer->BindToonForDraw();
    renderer->BindAlphaDither(alphaDither, cameraOpacity);
    m_Model->Draw(m_Transform.GetWorldMatrix() * visualOffset, m_Appearance, true);
}

void LucianDrone::DrawShadow(const Matrix& visualOffset)
{
    if (!m_Model || !m_Shader || !m_IsTransformInitialized) return;

    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        renderer->SetCullMode(D3D11_CULL_FRONT);
    }
    m_Shader->SetVertexGpu();
    m_Model->DrawGeometry(m_Transform.GetWorldMatrix() * visualOffset);
}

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
