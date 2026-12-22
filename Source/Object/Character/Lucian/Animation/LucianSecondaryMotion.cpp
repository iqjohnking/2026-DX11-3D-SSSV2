#include "Object/Character/Lucian/Animation/LucianSecondaryMotion.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "Graphics/Model/SkinnedModel.h"
#include "Object/Character/Lucian/Animation/LucianAnimationController.h"

using namespace DirectX::SimpleMath;

namespace
{
    // 現素材で Dress ウェイトを持つスカート。インポート後の並び順には依存しない。
    constexpr const char* kSkirtMeshName = "Cube.003";
    // 頭を正面へ向け切る・素材へ戻し切るまでの秒数。
    constexpr float kHeadAimBlendSeconds = 0.05f;
    // 正面までの回転のうち首が受け持つ割合。残りは頭が回る。
    constexpr float kNeckAimShare = 0.5f;
}

// ===== 準備 =====

bool LucianSecondaryMotion::Initialize(const SkinnedModel& model, const LucianSkirtSettings& skirt, const BoneSpringSettings& ear,
    const LucianDroneHoldSwaySettings& droneHoldSway, const LucianRunLeanSettings& runLean, int handNodeIndex, std::string& error)
{
    m_SkirtSettings = skirt;
    m_DroneHoldSwaySettings = droneHoldSway;
    m_HandNodeIndex = handNodeIndex;
    m_RunLeanSettings = runLean;
    const Skeleton& skeleton = model.GetSkeleton();
    m_HipsNodeIndex = skeleton.FindNodeIndex("Hips");
    m_SpineNodeIndex = skeleton.FindNodeIndex("Spine");
    if (m_HipsNodeIndex < 0 || m_SpineNodeIndex < 0 || skeleton.Nodes[m_SpineNodeIndex].ParentIndex != m_HipsNodeIndex)
    {
        error = "Lucian run lean needs Spine directly below Hips.";
        return false;
    }

    m_NeckNodeIndex = skeleton.FindNodeIndex("Neck");
    m_HeadNodeIndex = skeleton.FindNodeIndex("Head");
    if (m_NeckNodeIndex < 0 || m_HeadNodeIndex < 0 || skeleton.Nodes[m_HeadNodeIndex].ParentIndex != m_NeckNodeIndex)
    {
        error = "Lucian head aim needs Head directly below Neck.";
        return false;
    }

    // スカートメッシュを探す。インポート後の並び順には依存しない。
    const std::vector<SkinnedMeshData>& meshes = model.GetMeshes();
    const std::vector<SkinnedMeshData>::const_iterator skirtMesh = std::find_if(meshes.begin(), meshes.end(),
        [](const SkinnedMeshData& mesh) { return mesh.Name == kSkirtMeshName; });
    if (skirtMesh == meshes.end())
    {
        error = "Lucian model is missing the skirt mesh: " + std::string(kSkirtMeshName);
        return false;
    }
    m_SkirtMeshIndex = static_cast<std::size_t>(skirtMesh - meshes.begin());
    if (!m_SkirtCloth.Initialize(*skirtMesh, model.GetSkeleton(), m_SkirtSettings.Cloth, error)) return false;

    constexpr std::array<std::array<const char*, 2>, 8> kSkirtBoneNames =
    {{
        {"DressA1.L", "DressA3.L"}, {"DressB1.L", "DressB3.L"}, {"DressC1.L", "DressC3.L"}, {"DressD1.L", "DressD3.L"},
        {"DressA1.R", "DressA3.R"}, {"DressB1.R", "DressB3.R"}, {"DressC1.R", "DressC3.R"}, {"DressD1.R", "DressD3.R"},
    }};
    for (std::size_t i = 0; i < kSkirtBoneNames.size(); ++i)
    {
        if (!m_SkirtSprings[i].Initialize(model.GetSkeleton(), kSkirtBoneNames[i], m_SkirtSettings.Spring, error)) return false;
    }

    // スカートの衝突判定に使う脚のノード番号を探す。インポート後の並び順には依存しない。
    constexpr std::array<const char*, 6> legNodeNames =
    {
        "UpperLeg.L", "LowerLeg.L", "Foot.L", "UpperLeg.R", "LowerLeg.R", "Foot.R"
    };
    for (std::size_t i = 0; i < legNodeNames.size(); ++i)
    {
        m_SkirtLegNodeIndices[i] = model.GetSkeleton().FindNodeIndex(legNodeNames[i]);
        if (m_SkirtLegNodeIndices[i] < 0)
        {
            error = "Lucian skirt collision is missing the leg node: " + std::string(legNodeNames[i]);
            return false;
        }
    }
    constexpr std::array<std::array<const char*, 2>, 2> kEarBoneNames =
    {{
        {"Ear1.L", "Ear2.L"},
        {"Ear1.R", "Ear2.R"},
    }};
    for (std::size_t i = 0; i < kEarBoneNames.size(); ++i)
    {
        if (!m_EarSprings[i].Initialize(model.GetSkeleton(), kEarBoneNames[i], ear, error)) return false;
    }
    return true;
}

void LucianSecondaryMotion::SetSkirtBoneSpringEnabled(bool isEnabled)
{
    if (isEnabled == m_IsSkirtBoneSpringEnabled) return;

    m_IsSkirtBoneSpringEnabled = isEnabled;
    ResetSkirtMotion();
}

#if defined(_DEBUG)
void LucianSecondaryMotion::SetSkirtSettings(const LucianSkirtSettings& settings)
{
    m_SkirtSettings = settings;
    m_SkirtCloth.SetSettings(settings.Cloth);
    for (BoneSpringChain& strip : m_SkirtSprings)
    {
        strip.SetSettings(settings.Spring);
    }
}

void LucianSecondaryMotion::SetEarSpringSettings(const BoneSpringSettings& settings)
{
    for (BoneSpringChain& ear : m_EarSprings)
    {
        ear.SetSettings(settings);
    }
}
void LucianSecondaryMotion::SetRunLeanSettings(const LucianRunLeanSettings& settings)
{
    m_RunLeanSettings = settings;
    m_RunLeanDegrees = std::clamp(m_RunLeanDegrees, -settings.MaxDegrees, settings.MaxDegrees);
}
#endif

// ===== 毎フレーム =====

void LucianSecondaryMotion::UpdateDroneHoldSway(bool isGripActive, const Vector3& velocityBeforeMovement,
    const Vector3& velocityAfterMovement, float deltaTime)
{
    if (!isGripActive)
    {
        m_DroneHoldSwayImpulse = Vector3::Zero;
        m_DroneHoldSway = Vector3::Zero;
        return;
    }
    if (deltaTime <= 0.0f || m_DroneHoldSwaySettings.RatePerSecond <= 0.0f) return;

    // 水平速度が変わった分だけ、体が元の動きに引かれる。時間とともに傾きは元へ戻る。
    Vector3 velocityLag = velocityBeforeMovement - velocityAfterMovement;
    velocityLag.y = 0.0f;
    m_DroneHoldSwayImpulse += velocityLag;
    const float time = m_DroneHoldSwaySettings.RatePerSecond * deltaTime;
    const float decay = std::exp(-time);
    const float impulseBlend = (decay > 0.0f) ? time * decay : 0.0f;
    m_DroneHoldSway = m_DroneHoldSway * decay + m_DroneHoldSwayImpulse * impulseBlend;
    m_DroneHoldSwayImpulse *= decay;
}

void LucianSecondaryMotion::UpdateRunLean(LucianAnimationController& animation, bool isGroundRunning,
    float horizontalSpeed, float moveTurnRadians, float deltaTime)
{
    if (!isGroundRunning)
    {
        m_RunLeanDegrees = 0.0f;
        return;
    }
    if (deltaTime > 0.0f)
    {
        float targetDegrees = 0.0f;
        if (horizontalSpeed >= m_RunLeanSettings.MinSpeed)
        {
            const float deadZone = DirectX::XMConvertToRadians(m_RunLeanSettings.TurnDeadZoneDegreesPerSecond);
            const float turnRate = moveTurnRadians / deltaTime;
            const float turnStrength = std::max(std::abs(turnRate) - deadZone, 0.0f);
            const float lateralAcceleration = horizontalSpeed * turnStrength;
            const float leanDegrees = lateralAcceleration * m_RunLeanSettings.DegreesPerLateralAcceleration;
            targetDegrees = std::copysign(std::min(leanDegrees, m_RunLeanSettings.MaxDegrees), turnRate);
        }
        const bool isReturning = std::abs(targetDegrees) < std::abs(m_RunLeanDegrees);
        const float rate = isReturning ? m_RunLeanSettings.ReturnRatePerSecond : m_RunLeanSettings.LeanRatePerSecond;
        m_RunLeanDegrees = std::lerp(m_RunLeanDegrees, targetDegrees, -std::expm1(-rate * deltaTime));
    }
    if (std::abs(m_RunLeanDegrees) < 1.0e-4f) return;

    // 腰で脚も少し傾け、残りは背骨で加える。足はこの後に IK で地面へ合わせる。
    const float hipsDegrees = m_RunLeanDegrees * m_RunLeanSettings.HipsShare;
    const float spineDegrees = m_RunLeanDegrees - hipsDegrees;
    animation.ModifyLocalPose([&](const Skeleton& skeleton, std::vector<Matrix>& localPose)
    {
        const auto tilt = [](Matrix& local, const Matrix& parentModel, float degrees)
        {
            const Matrix modelToParent = parentModel.Invert();
            Vector3 axis = Vector3::TransformNormal(Vector3::Backward, modelToParent);
            axis.Normalize();
            const Vector3 position = local.Translation();
            local *= Matrix::CreateFromAxisAngle(axis, DirectX::XMConvertToRadians(degrees));
            local.Translation(position);
        };
        const int hipsParentIndex = skeleton.Nodes[m_HipsNodeIndex].ParentIndex;
        const Matrix hipsParentModel = animation.GetNodeModelMatrix(hipsParentIndex);
        Matrix& hips = localPose[m_HipsNodeIndex];
        tilt(hips, hipsParentModel, hipsDegrees);

        const Matrix hipsModel = hips * hipsParentModel;
        tilt(localPose[m_SpineNodeIndex], hipsModel, spineDegrees);
    });
}

void LucianSecondaryMotion::UpdateHeadAim(LucianAnimationController& animation, float deltaTime)
{
    // 次の素材へ混ざり切るまでは横向きの頭が残るので、混合元の間も向け続ける。
    const bool isAiming = animation.GetDisplayAnimationState() == LucianAnimationState::DroneBeam ||
        animation.GetTransitionSource() == LucianAnimationState::DroneBeam;
    const float step = deltaTime / kHeadAimBlendSeconds;
    m_HeadAimWeight = std::clamp(m_HeadAimWeight + (isAiming ? step : -step), 0.0f, 1.0f);
    if (m_HeadAimWeight <= 0.0f) return;

    animation.ModifyLocalPose([&](const Skeleton& skeleton, std::vector<Matrix>& localPose)
    {
        // 頭のモデル空間の向きを、正面で水平（回転なし）へ share の分だけ近づける回転。
        const auto turnToFront = [](const Matrix& headModel, float share)
        {
            Matrix pose = headModel;
            Vector3 scale;
            Quaternion rotation;
            Vector3 position;
            if (!pose.Decompose(scale, rotation, position)) return Quaternion::Identity;

            Quaternion toFront;
            rotation.Inverse(toFront);
            return Quaternion::Slerp(Quaternion::Identity, toFront, share);
        };
        // 関節の位置を変えずに、モデル空間の回転を加える。
        const auto rotate = [](Matrix& local, const Matrix& parentModel, const Quaternion& turn)
        {
            Matrix model = local * parentModel;
            const Vector3 position = model.Translation();
            model *= Matrix::CreateFromQuaternion(turn);
            model.Translation(position);
            local = model * parentModel.Invert();
        };
        const Matrix neckParentModel = animation.GetNodeModelMatrix(skeleton.Nodes[m_NeckNodeIndex].ParentIndex);
        Matrix& neck = localPose[m_NeckNodeIndex];
        Matrix& head = localPose[m_HeadNodeIndex];
        rotate(neck, neckParentModel, turnToFront(head * neck * neckParentModel, kNeckAimShare * m_HeadAimWeight));

        const Matrix neckModel = neck * neckParentModel;
        rotate(head, neckModel, turnToFront(head * neckModel, m_HeadAimWeight));
    });
}

void LucianSecondaryMotion::Update(LucianAnimationController& animation, const Matrix& world, const Vector3& scale,
    bool isGripActive, float deltaTime)
{
    UpdateEarSprings(animation, world, isGripActive, deltaTime);
    UpdateSkirt(animation, world, scale, isGripActive, deltaTime);
}

// ===== 細部 =====

Matrix LucianSecondaryMotion::GetDroneHoldSwayOffset(const LucianAnimationController& animation, const Matrix& world, bool isGripActive) const
{
    if (!isGripActive) return Matrix::Identity;

    const Vector3 axis = m_DroneHoldSway.Cross(Vector3::Up);
    const float swaySpeed = axis.Length();
    const float degrees = std::min(swaySpeed * m_DroneHoldSwaySettings.DegreesPerSpeed, m_DroneHoldSwaySettings.MaxDegrees);
    if (swaySpeed <= 1.0e-6f || degrees <= 0.0f) return Matrix::Identity;

    // 左手を支点に表示だけを回し、掴む位置を保つ。
    const Vector3 handPosition = (animation.GetNodeModelMatrix(m_HandNodeIndex) * world).Translation();
    const Matrix rotation = Matrix::CreateFromAxisAngle(axis / swaySpeed, DirectX::XMConvertToRadians(degrees));
    return Matrix::CreateTranslation(-handPosition) * rotation * Matrix::CreateTranslation(handPosition);
}

void LucianSecondaryMotion::UpdateEarSprings(LucianAnimationController& animation, const Matrix& world, bool isGripActive, float deltaTime)
{
    const Matrix swayedWorld = world * GetDroneHoldSwayOffset(animation, world, isGripActive);
    animation.ModifyLocalPose([&](const Skeleton& skeleton, std::vector<Matrix>& localPose)
    {
        for (BoneSpringChain& ear : m_EarSprings)
        {
            ear.Apply(skeleton, localPose, swayedWorld, deltaTime);
        }
    });
}

void LucianSecondaryMotion::UpdateSkirt(LucianAnimationController& animation, const Matrix& world, const Vector3& scale,
    bool isGripActive, float deltaTime)
{
    const Matrix swayedWorld = world * GetDroneHoldSwayOffset(animation, world, isGripActive);
    // 非等方拡縮では、最大軸を使って脚の厚みを保守的に覆う。
    const float radiusScale = std::max({std::abs(scale.x), std::abs(scale.y), std::abs(scale.z)});
    const float thighRadius = m_IsSkirtBoneSpringEnabled ? m_SkirtSettings.SpringThighRadius : m_SkirtSettings.ThighRadius;
    const float calfRadius = m_IsSkirtBoneSpringEnabled ? m_SkirtSettings.SpringCalfRadius : m_SkirtSettings.CalfRadius;
    const float legMargin = m_IsSkirtBoneSpringEnabled ? m_SkirtSettings.SpringLegMargin : m_SkirtSettings.LegMargin;
    std::array<BoundingCapsule, 4> capsules;
    for (std::size_t leg = 0; leg < 2; ++leg)
    {
        const std::size_t first = leg * 3;
        // 関節位置を使う。スキニング用 Offset を含む骨行列からは求めない。
        const Vector3 hip = (animation.GetNodeModelMatrix(m_SkirtLegNodeIndices[first]) * swayedWorld).Translation();
        const Vector3 knee = (animation.GetNodeModelMatrix(m_SkirtLegNodeIndices[first + 1]) * swayedWorld).Translation();
        const Vector3 ankle = (animation.GetNodeModelMatrix(m_SkirtLegNodeIndices[first + 2]) * swayedWorld).Translation();
        capsules[leg * 2] = {hip, knee, (thighRadius + legMargin) * radiusScale};
        capsules[leg * 2 + 1] = {knee, ankle, (calfRadius + legMargin) * radiusScale};
    }
    if (!m_IsSkirtBoneSpringEnabled)
    {
        m_SkirtCloth.Update(deltaTime, animation.GetBoneMatrices(), swayedWorld, capsules);
        return;
    }
    animation.ModifyLocalPose([&](const Skeleton& skeleton, std::vector<Matrix>& localPose)
    {
        for (BoneSpringChain& strip : m_SkirtSprings)
        {
            strip.Apply(skeleton, localPose, swayedWorld, deltaTime, capsules);
        }
    });
}

void LucianSecondaryMotion::ResetMotion()
{
    m_RunLeanDegrees = 0.0f;
    m_HeadAimWeight = 0.0f;
    ResetSkirtMotion();
    for (BoneSpringChain& ear : m_EarSprings)
    {
        ear.ResetMotion();
    }
}

void LucianSecondaryMotion::ResetSkirtMotion()
{
    // 布の姿勢が無効になると、布を更新しない間は元のメッシュが描かれる。
    m_SkirtCloth.ResetMotion();
    for (BoneSpringChain& strip : m_SkirtSprings)
    {
        strip.ResetMotion();
    }
}
