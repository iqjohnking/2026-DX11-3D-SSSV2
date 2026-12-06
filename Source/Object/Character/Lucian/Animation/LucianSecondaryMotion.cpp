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
}

// ===== 準備 =====

bool LucianSecondaryMotion::Initialize(const SkinnedModel& model, const LucianSkirtSettings& skirt, const BoneSpringSettings& ear,
    const LucianDroneHoldSwaySettings& droneHoldSway, int handNodeIndex, std::string& error)
{
    m_SkirtSettings = skirt;
    m_DroneHoldSwaySettings = droneHoldSway;
    m_HandNodeIndex = handNodeIndex;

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
