#include "Object/Character/Lucian/Equipment/LucianSword.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Collision/CollisionGeometry.h"

#include "Graphics/Animation/AnimationClip.h"
#include "Graphics/Animation/Skeleton.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Model/StaticModel.h"

#include "Object/Character/Lucian/Equipment/LucianSwordTrail.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr const char* kModelPath = "assets/model/katana_prototype2-1.0.0/katana_prototype2.fbx";
    // FBX の単位をワールド単位へ換算する。
    constexpr float kModelScale = 0.01f;

    Matrix MakeOffset(const Vector3& position, const Vector3& rotationDegrees)
    {
        return Matrix::CreateScale(kModelScale) *
            Matrix::CreateFromYawPitchRoll(
                DirectX::XMConvertToRadians(rotationDegrees.y),
                DirectX::XMConvertToRadians(rotationDegrees.x),
                DirectX::XMConvertToRadians(rotationDegrees.z)) *
            Matrix::CreateTranslation(position);
    }
}

bool LucianSword::Initialize(const Skeleton& skeleton, const LucianSwordSettings& settings, std::string& error)
{
    if (!std::isfinite(settings.BackFollowSpeed) || settings.BackFollowSpeed < 0.0f)
    {
        error = "Lucian sword follow speed must not be negative.";
        return false;
    }
    const int gripNode = skeleton.FindNodeIndex("Hand.R");
    const int backNode = skeleton.FindNodeIndex("Chest");
    if (gripNode < 0 || backNode < 0)
    {
        error = "Lucian skeleton is missing Hand.R or Chest attachment node.";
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

    // 剣身の向きはモデルの最も長い軸とみなす。値は素材から求め、調整値として持たない。
    const Vector3& size = model->GetLocalSize();
    Vector3 halfAxis = Vector3::Zero;
    if (size.x >= size.y && size.x >= size.z)
    {
        halfAxis.x = size.x * 0.5f;
    }
    else if (size.y >= size.z)
    {
        halfAxis.y = size.y * 0.5f;
    }
    else
    {
        halfAxis.z = size.z * 0.5f;
    }
    m_BladeLocalStart = model->GetLocalCenter() - halfAxis;
    m_BladeLocalEnd = model->GetLocalCenter() + halfAxis;
    m_Model = std::move(model);
    m_Shader = std::move(shader);
    m_Settings = settings;
    m_GripNodeIndex = gripNode;
    m_BackNodeIndex = backNode;
    m_IsBackFollowInitialized = false;
    DisableAttackHitbox();
    return true;
}

void LucianSword::Update(
    const Matrix& characterWorld,
    const Matrix& gripNodeModel,
    const Matrix& backNodeModel,
    bool isInCombatMode,
    float deltaTime)
{
    m_CharacterWorld = characterWorld;
    if (m_GripNodeIndex < 0 || m_BackNodeIndex < 0) return;

    const Matrix gripModel = MakeOffset(m_Settings.GripPosition, m_Settings.GripRotationDegrees) * gripNodeModel;
    if (isInCombatMode)
    {
        // 戦闘終了時は、最後に握っていた姿勢から背中へ移動する。
        m_BackSmoothedModel = gripModel;
        m_IsBackFollowInitialized = true;
        m_World = gripModel * characterWorld;
        UpdateTrail(deltaTime);
        return;
    }
    const Matrix targetBackModel = MakeOffset(m_Settings.BackPosition, m_Settings.BackRotationDegrees) * backNodeModel;
    if (!m_IsBackFollowInitialized)
    {
        m_BackSmoothedModel = targetBackModel;
        m_IsBackFollowInitialized = true;
    }
    else
    {
        const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
        const float blend = 1.0f - std::exp(-m_Settings.BackFollowSpeed * safeDeltaTime);
        const AnimationTransform currentPose = AnimationClip::DecomposeLocalMatrix(m_BackSmoothedModel);
        const AnimationTransform targetPose = AnimationClip::DecomposeLocalMatrix(targetBackModel);
        Quaternion rotation = Quaternion::Slerp(currentPose.Rotation, targetPose.Rotation, blend);
        rotation.Normalize();
        m_BackSmoothedModel = Matrix::CreateScale(Vector3::Lerp(currentPose.Scale, targetPose.Scale, blend)) *
            Matrix::CreateFromQuaternion(rotation) *
            Matrix::CreateTranslation(Vector3::Lerp(currentPose.Position, targetPose.Position, blend));
    }
    m_World = m_BackSmoothedModel * characterWorld;
    UpdateTrail(deltaTime);
}

void LucianSword::UpdateTrail(float deltaTime)
{
    const std::shared_ptr<LucianSwordTrail> trail = m_Trail.lock();
    // 停止中と非更新の呼び出し（deltaTime が 0）では、サンプリングも窓の終了判定もしない。
    if (!trail || !std::isfinite(deltaTime) || deltaTime <= 0.0f) return;

    // 判定と同じ条件。一フレームで開閉した窓もそのフレームの点を残す。
    const bool isWindowActive = (m_IsAttackHitboxEnabled || m_IsAttackWindowPassedThisFrame) && m_IsBackFollowInitialized;
    if (!isWindowActive)
    {
        trail->EndSegment();
        return;
    }
    const Vector3 tip = Vector3::Transform(m_BladeLocalEnd, m_World);
    const Vector3 rootLocal = Vector3::Lerp(m_BladeLocalStart, m_BladeLocalEnd, trail->GetBladeStartRatio(m_AttackStrength));
    trail->AddSample(m_AttackStrength, Vector3::Transform(rootLocal, m_World), tip);
}

void LucianSword::Attack()
{
    // 動作開始だけでは判定を開かない。素材の HitboxOn を待つ。
    DisableAttackHitbox();
}

void LucianSword::EnableAttackHitbox(float radius, HitStrength strength)
{
    m_AttackHitboxRadius = radius;
    m_AttackStrength = strength;
    m_IsAttackHitboxEnabled = std::isfinite(radius) && radius > 0.0f;
    m_IsAttackWindowPassedThisFrame = m_IsAttackWindowPassedThisFrame || m_IsAttackHitboxEnabled;
}

// 現在の剣の姿勢（m_World）で剣身の両端をワールドへ移す。太さはキャラクターの拡大率に合わせる。
bool LucianSword::TryGetAttackCollider(BoundingCapsule& outCapsule) const
{
    if (!m_IsAttackHitboxEnabled && !m_IsAttackWindowPassedThisFrame) return false;

    if (!m_IsBackFollowInitialized) return false;

    outCapsule.StartPoint = Vector3::Transform(m_BladeLocalStart, m_World);
    outCapsule.EndPoint = Vector3::Transform(m_BladeLocalEnd, m_World);
    const float scale = std::max({m_CharacterWorld.Right().Length(), m_CharacterWorld.Up().Length(),
        m_CharacterWorld.Backward().Length()});
    outCapsule.Radius = m_AttackHitboxRadius * scale;
    return true;
}

void LucianSword::Draw(const AlphaDitherParams& alphaDither, float cameraOpacity, const Matrix& visualOffset)
{
    if (!m_Model || !m_Shader || !m_IsBackFollowInitialized) return;

    m_Shader->SetGpu();
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    renderer->BindToonForDraw();
    renderer->BindAlphaDither(alphaDither, cameraOpacity);
    m_Model->Draw(m_World * visualOffset, m_Appearance);
}

void LucianSword::DrawShadow(const Matrix& visualOffset)
{
    if (!m_Model || !m_Shader || !m_IsBackFollowInitialized) return;

    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        renderer->SetCullMode(D3D11_CULL_FRONT);
    }
    m_Shader->SetVertexGpu();
    m_Model->DrawGeometry(m_World * visualOffset);
}

void LucianSword::DrawCopies(std::span<const Matrix> poses, const AlphaDitherParams& alphaDither, float cameraOpacity)
{
    if (!m_Model || !m_Shader || poses.empty()) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    m_Shader->SetGpu();
    renderer->BindToonForDraw();
    renderer->BindAlphaDither(alphaDither, cameraOpacity);
    for (const Matrix& pose : poses)
    {
        m_Model->Draw(Matrix::CreateScale(kModelScale) * pose, m_Appearance);
    }
}

void LucianSword::DrawCopiesShadow(std::span<const Matrix> poses)
{
    if (!m_Model || !m_Shader || poses.empty()) return;

    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        renderer->SetCullMode(D3D11_CULL_FRONT);
    }
    m_Shader->SetVertexGpu();
    for (const Matrix& pose : poses)
    {
        m_Model->DrawGeometry(Matrix::CreateScale(kModelScale) * pose);
    }
}

void LucianSword::AddTrailSample(const Matrix& pose, std::uint64_t streamId)
{
    const std::shared_ptr<LucianSwordTrail> trail = m_Trail.lock();
    if (!trail) return;

    const Matrix world = Matrix::CreateScale(kModelScale) * pose;
    const Vector3 rootLocal = Vector3::Lerp(m_BladeLocalStart, m_BladeLocalEnd, trail->GetBladeStartRatio(HitStrength::Light));
    trail->AddSample(HitStrength::Light, Vector3::Transform(rootLocal, world), Vector3::Transform(m_BladeLocalEnd, world), streamId);
}

void LucianSword::EndTrail(std::uint64_t streamId)
{
    if (const std::shared_ptr<LucianSwordTrail> trail = m_Trail.lock())
    {
        trail->EndSegment(streamId);
    }
}

bool LucianSword::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    return !cancelled.load() && resources->LoadModel(kModelPath, error) &&
        !cancelled.load() && resources->LoadShader("shader/SU_VS.cso", "shader/SU_Toon_AlphaDitherPS.cso", error);
}
