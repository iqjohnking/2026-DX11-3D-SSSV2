#include "Object/Character/Lucian/Equipment/LucianSword.h"
#include "Object/Transform.h"

#include "Graphics/Model/ModelRenderer.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Collision/CollisionGeometry.h"

#include "Graphics/Animation/AnimationClip.h"
#include "Graphics/Animation/Skeleton.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Model/StaticModel.h"

#include "Object/Character/Lucian/Effects/LucianSwordTrail.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr const char* kModelPath = "assets/model/katana_prototype2-1.0.0/katana_prototype2.fbx";
    // FBX の単位をワールド単位へ換算する。
    constexpr float kModelScale = 0.01f;
    // 切っ先の速さ（単位/秒）の二乗がこれ以下なら、動いていないものとして向きを定めない。
    constexpr float kMinSwingSpeedSquared = 1.0e-4f;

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

// ===== 準備 =====

bool LucianSword::Initialize(const Skeleton& skeleton, const LucianSwordSettings& settings, std::string& error)
{
    m_CharacterPose = std::make_shared<TransformNode>();
    m_Pose.SetParent(m_CharacterPose);
    if (!std::isfinite(settings.BackFollowSpeed) || settings.BackFollowSpeed < 0.0f)
    {
        error = "Lucian sword follow speed must not be negative.";
        return false;
    }
    // 骨の有無は骨格が要るので、読み込み時ではなくここで確かめる。
    const int handNode = skeleton.FindNodeIndex(settings.HandSocket.Bone);
    if (handNode < 0)
    {
        error = "assets/settings/lucian.json.sword.handSocket.bone: \"" + settings.HandSocket.Bone + "\" is not in the Lucian skeleton.";
        return false;
    }
    const int backNode = skeleton.FindNodeIndex(settings.BackSocket.Bone);
    if (backNode < 0)
    {
        error = "assets/settings/lucian.json.sword.backSocket.bone: \"" + settings.BackSocket.Bone + "\" is not in the Lucian skeleton.";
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
    m_HandNodeIndex = handNode;
    m_BackNodeIndex = backNode;
    m_IsBackFollowInitialized = false;
    m_HasPreviousTip = false;
    m_WasInCombatMode = false;
    m_TipVelocity = Vector3::Zero;
    m_TrailStyleName.clear();
    m_TrailSwingSeconds = 0.0f;
    m_PreviousTrailBodyPosition.reset();
    return true;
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

// ===== 毎フレーム =====

void LucianSword::Update(
    const Matrix& characterWorld,
    const Matrix& handNodeModel,
    const Matrix& backNodeModel,
    bool isInCombatMode,
    float deltaTime)
{
    m_CharacterPose->SetLocalMatrix(characterWorld);
    if (m_HandNodeIndex < 0 || m_BackNodeIndex < 0) return;

    const Matrix handModel = Transform::ComposeMatrix(MakeOffset(m_Settings.HandSocket.Position, m_Settings.HandSocket.RotationDegrees), handNodeModel);
    if (isInCombatMode)
    {
        // 戦闘終了時は、最後に握っていた姿勢から背中へ移動する。
        m_BackSmoothedModel = handModel;
        m_IsBackFollowInitialized = true;
        m_Pose.SetLocalMatrix(handModel);
        OnPoseUpdated(isInCombatMode, deltaTime);
        return;
    }
    const Matrix targetBackModel = Transform::ComposeMatrix(MakeOffset(m_Settings.BackSocket.Position, m_Settings.BackSocket.RotationDegrees), backNodeModel);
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
    m_Pose.SetLocalMatrix(m_BackSmoothedModel);
    OnPoseUpdated(isInCombatMode, deltaTime);
}

Matrix LucianSword::GetWorldMatrix() const
{
    return m_Pose.GetWorldMatrix();
}

void LucianSword::Draw(const AlphaDitherParams& alphaDither, float cameraOpacity, const Matrix& visualOffset)
{
    if (!m_Model || !m_Shader || !m_IsBackFollowInitialized) return;

    ModelDrawSettings settings;
    settings.AlphaDither = alphaDither;
    settings.CameraOpacity = cameraOpacity;
    ModelRenderer::Draw(*m_Model, *m_Shader, GetWorldMatrix() * visualOffset, m_Appearance, settings);
}

void LucianSword::DrawShadow(const Matrix& visualOffset)
{
    if (!m_Model || !m_Shader || !m_IsBackFollowInitialized) return;

    ModelRenderer::DrawShadow(*m_Model, *m_Shader, GetWorldMatrix() * visualOffset);
}

void LucianSword::DrawCopies(std::span<const Matrix> poses, const AlphaDitherParams& alphaDither, float cameraOpacity)
{
    if (!m_Model || !m_Shader || poses.empty()) return;

    ModelDrawSettings settings;
    settings.AlphaDither = alphaDither;
    settings.CameraOpacity = cameraOpacity;
    ModelRenderer::DrawCopies(*m_Model, *m_Shader, Matrix::CreateScale(kModelScale), poses, m_Appearance, settings);
}

void LucianSword::DrawCopiesShadow(std::span<const Matrix> poses)
{
    if (!m_Model || !m_Shader || poses.empty()) return;

    ModelRenderer::DrawCopiesShadow(*m_Model, *m_Shader, Matrix::CreateScale(kModelScale), poses);
}

// ===== 終了 =====

void LucianSword::EndTrail(std::uint64_t streamId)
{
    if (const std::shared_ptr<LucianSwordTrail> trail = m_Trail.lock())
    {
        trail->EndSegment(streamId);
    }
}

// ===== 細部 =====

void LucianSword::GetEffectPose(const Vector3& localOffset, Vector3& outPosition, Quaternion& outRotation) const
{
    outPosition = Vector3::Transform(m_BladeLocalStart + localOffset, GetWorldMatrix());
    Vector3 blade = m_BladeWorldEnd - m_BladeWorldStart;
    if (blade.LengthSquared() <= 1.0e-8f)
    {
        outRotation = Quaternion::Identity;
        return;
    }
    blade.Normalize();
    // 局所 Y を刀身方向へ回す最短の回転。真逆のときは任意の水平軸で半回転する。
    const float cosine = std::clamp(Vector3::Up.Dot(blade), -1.0f, 1.0f);
    Vector3 axis = Vector3::Up.Cross(blade);
    if (axis.LengthSquared() <= 1.0e-8f)
    {
        outRotation = cosine > 0.0f ? Quaternion::Identity : Quaternion::CreateFromAxisAngle(Vector3::UnitX, DirectX::XM_PI);
        return;
    }
    axis.Normalize();
    outRotation = Quaternion::CreateFromAxisAngle(axis, std::acos(cosine));
}

void LucianSword::OnPoseUpdated(bool isInCombatMode, float deltaTime)
{
    // 剣身の両端はこの姿勢で一度だけ求め、判定・軌跡・斬撃の向きが同じ値を使う。
    const Matrix world = GetWorldMatrix();
    m_BladeWorldStart = Vector3::Transform(m_BladeLocalStart, world);
    m_BladeWorldEnd = Vector3::Transform(m_BladeLocalEnd, world);
    UpdateTipVelocity(isInCombatMode, deltaTime);
    UpdateTrail(deltaTime);
}

void LucianSword::UpdateTipVelocity(bool isInCombatMode, float deltaTime)
{
    if (isInCombatMode != m_WasInCombatMode)
    {
        m_WasInCombatMode = isInCombatMode;
        m_HasPreviousTip = false;
        m_TipVelocity = Vector3::Zero;
    }
    // 本体の移動（突進・落下）は含めず、本体の位置からの相対で見る。本体の回転による振りは含める。
    const Vector3 tip = m_BladeWorldEnd - m_CharacterPose->GetWorldPosition();
    if (!std::isfinite(deltaTime) || deltaTime <= 0.0f)
    {
        // 配置や押し戻しなど時間が進まない更新の姿勢変化は、動きとして数えない。
        m_PreviousTip = tip;
        m_HasPreviousTip = true;
        return;
    }
    if (m_HasPreviousTip)
    {
        m_TipVelocity = (tip - m_PreviousTip) / deltaTime;
    }
    m_PreviousTip = tip;
    m_HasPreviousTip = true;
}

Vector3 LucianSword::GetSwingDirection() const
{
    if (m_HasPreviousTip && m_TipVelocity.LengthSquared() > kMinSwingSpeedSquared)
    {
        Vector3 direction = m_TipVelocity;
        direction.Normalize();
        return direction;
    }
    Vector3 blade = m_BladeWorldEnd - m_BladeWorldStart;
    if (blade.LengthSquared() <= kMinSwingSpeedSquared)
    {
        return Vector3::Forward;
    }
    blade.Normalize();
    return blade;
}

void LucianSword::UpdateTrail(float deltaTime)
{
    const std::shared_ptr<LucianSwordTrail> trail = m_Trail.lock();
    // 停止中と非更新の呼び出し（deltaTime が 0）では、サンプリングも窓の終了判定もしない。
    if (!trail || !std::isfinite(deltaTime) || deltaTime <= 0.0f) return;

    // 振り終えた後も、残った軌跡は消えるまで本体に付いていく。
    const Vector3 bodyPosition = m_CharacterPose->GetWorldPosition();
    if (m_PreviousTrailBodyPosition)
    {
        trail->MoveFollowingSegments(bodyPosition - *m_PreviousTrailBodyPosition);
    }
    m_PreviousTrailBodyPosition = bodyPosition;

    if (m_TrailStyleName.empty() || !m_IsBackFollowInitialized)
    {
        trail->EndSegment();
        return;
    }
    const Vector3 root = Vector3::Lerp(m_BladeWorldStart, m_BladeWorldEnd, trail->GetBladeStartRatio(m_TrailStyleName));
    trail->AddSample(m_TrailStyleName, m_TrailSwingSeconds, root, m_BladeWorldEnd, 0, m_IsTrailFollowingBody);
    m_TrailSwingSeconds += deltaTime;
}

// 現在の剣の姿勢で剣身の両端をワールドへ移す。太さはキャラクターの拡大率に合わせる。
bool LucianSword::TryGetBladeCapsule(float radius, BoundingCapsule& outCapsule) const
{
    if (!m_IsBackFollowInitialized || !std::isfinite(radius) || radius <= 0.0f) return false;

    outCapsule.StartPoint = m_BladeWorldStart;
    outCapsule.EndPoint = m_BladeWorldEnd;
    const Matrix characterWorld = m_CharacterPose->GetWorldMatrix();
    const float scale = std::max({characterWorld.Right().Length(), characterWorld.Up().Length(), characterWorld.Backward().Length()});
    outCapsule.Radius = radius * scale;
    return true;
}

void LucianSword::AddTrailSample(const Matrix& pose, float swingSeconds, std::uint64_t streamId)
{
    const std::shared_ptr<LucianSwordTrail> trail = m_Trail.lock();
    if (!trail) return;

    const Matrix world = Matrix::CreateScale(kModelScale) * pose;
    const char* styleName = LucianSwordTrailStyleSet::GetStrengthName(HitStrength::Light);
    const Vector3 rootLocal = Vector3::Lerp(m_BladeLocalStart, m_BladeLocalEnd, trail->GetBladeStartRatio(styleName));
    trail->AddSample(styleName, swingSeconds, Vector3::Transform(rootLocal, world), Vector3::Transform(m_BladeLocalEnd, world), streamId);
}
