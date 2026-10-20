#include "LucianDrone.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include "ResourceManager.h"
#include "StaticModel.h"
#include "Shader.h"
#include "Renderer.h"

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
        !std::isfinite(settings.RotationSpeed) || settings.RotationSpeed < 0.0f ||
        !std::isfinite(settings.DisplayDiameter) || settings.DisplayDiameter <= 0.0f)
    {
        error = "Lucian drone follow speeds must not be negative and the display diameter must be positive.";
        return false;
    }
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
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
    m_Settings = settings;
    m_Transform.SetScale(Vector3(m_Settings.DisplayDiameter / diameter));
    m_Model = std::move(model);
    m_Shader = std::move(shader);
    m_TransformInitialized = false;
    return true;
}

void LucianDrone::Update(const Vector3& characterPosition, float characterYaw, float deltaTime)
{
    const Vector3 target = characterPosition +
        Vector3::TransformNormal(m_Settings.Offset, Matrix::CreateRotationY(characterYaw));
    const float targetYaw = characterYaw + kModelYawOffset;
    if (!m_TransformInitialized)
    {
        m_Transform.SetPosition(target);
        m_Transform.SetRotation({0.0f, targetYaw, 0.0f});
        m_TransformInitialized = true;
        return;
    }
    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    const float positionBlend = 1.0f - std::exp(-m_Settings.FollowSpeed * safeDeltaTime);
    const float rotationBlend = 1.0f - std::exp(-m_Settings.RotationSpeed * safeDeltaTime);
    m_Transform.SetPosition(Vector3::Lerp(m_Transform.GetPosition(), target, positionBlend));
    const float yaw = m_Transform.GetRotation().y;
    m_Transform.SetRotation({0.0f,
        yaw + std::remainder(targetYaw - yaw, DirectX::XM_2PI) * rotationBlend, 0.0f});
}

void LucianDrone::Fire(ObjectManager& objects)
{
    (void)objects;
    // 未実装。発射位置・方向・速度を設定した DroneProjectile を生成し、集合へ渡す。
}

bool LucianDrone::TryToggleContinuousFire()
{
    // 未実装。射撃の実装前は切替成功として扱わず、停止状態を保つ。
    return false;
}

bool LucianDrone::TryFireProgram(ObjectManager& objects)
{
    (void)objects;
    // 未実装。冷却を確認し、Program 弾をシーンの集合へ渡す。
    return false;
}

void LucianDrone::UpdateShooting(ObjectManager& objects, float deltaTime)
{
    (void)objects;
    (void)deltaTime;
    // 未実装。通常射撃の間隔と Program の冷却を進め、発射時に Fire を呼ぶ。
}

void LucianDrone::Draw()
{
    if (!m_Model || !m_Shader || !m_TransformInitialized) return;
    m_Shader->SetGpu();
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    renderer->BindToonForDraw();
    renderer->BindAlphaDitherWithoutFarFade();
    m_Model->Draw(m_Transform.GetWorldMatrix(), m_Appearance, true);
}

void LucianDrone::DrawShadow()
{
    if (!m_Model || !m_Shader || !m_TransformInitialized) return;
    Renderer::GetInstance()->SetCullMode(D3D11_CULL_FRONT);
    m_Shader->SetVertexGpu();
    m_Model->DrawGeometry(m_Transform.GetWorldMatrix());
}
