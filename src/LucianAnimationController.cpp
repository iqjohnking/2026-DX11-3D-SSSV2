#include "LucianAnimationController.h"

#include <utility>
#include <cmath>
#include "ResourceManager.h"
#include "Transform.h"

namespace
{
    using State = LucianAnimationController::State;


    FootIK::Settings MakeLucianFootIKSettings()
    {
        FootIK::Settings settings;
        settings.LeftUpperLeg = "UpperLeg.L";
        settings.LeftLowerLeg = "LowerLeg.L";
        settings.LeftFoot = "Foot.L";
        settings.LeftToes = "Toes.L";
        settings.RightUpperLeg = "UpperLeg.R";
        settings.RightLowerLeg = "LowerLeg.R";
        settings.RightFoot = "Foot.R";
        settings.RightToes = "Toes.R";
        settings.ToesUpAxisLocal = DirectX::SimpleMath::Vector3(0.0f, -0.1f, -1.0f);
        return settings;
    }

    constexpr const char* kStateNames[] =
    {
        "Idle", "CombatIdle", "Walk", "Jog", "Run", "RunTurn180", "DashForward", "DashBackward",
        "AttackA", "AttackARecovery", "AttackB", "AttackBRecovery", "AttackC", "JumpStart", "AirIdle", "Land",
    };
    static_assert(std::size(kStateNames) == LucianAnimationController::kStateCount);
    bool IsValid(State state)
    {
        return static_cast<std::size_t>(state) < LucianAnimationController::kStateCount;
    }

    float GetYaw(const DirectX::SimpleMath::Matrix& matrix)
    {
        using DirectX::SimpleMath::Vector3;
        const Vector3 forward = Vector3::TransformNormal(Vector3::Forward, matrix);
        return std::atan2(-forward.x, -forward.z);
    }
}

bool LucianAnimationController::Initialize(const std::string& modelPath, const Skeleton& skeleton, const LucianActions& actions, std::string& error)
{
    error.clear();
    std::array<std::shared_ptr<const AnimationClip>, kStateCount> clips;
    const auto resources = ResourceManager::GetInstance();
    for (std::size_t i = 0; i < kStateCount; ++i)
    {
        const std::string path = std::string("assets/model/DrHeart_Lucian_SF/") + actions.Find(static_cast<State>(i))->AnimationFile;
        clips[i] = resources->LoadAnimationClip(modelPath, path, error);
        if (!clips[i])
        {
            error = std::string("Lucian animation ") + kStateNames[i] + ": " + error;
            return false;
        }
    }
    if (!m_Animator.Initialize(skeleton))
    {
        error = "Lucian skeleton is invalid.";
        return false;
    }
    if (!m_FootIK.Initialize(skeleton, MakeLucianFootIKSettings()))
    {
        error = "Lucian skeleton is missing a valid Foot IK leg chain.";
        return false;
    }
    m_RootMotionNodeIndex = skeleton.FindNodeIndex("Hips");
    if (m_RootMotionNodeIndex < 0)
    {
        error = "Lucian skeleton is missing the Hips node required for RunTurn180.";
        return false;
    }
    m_Clips = std::move(clips);
    m_Actions = &actions;
    return PlayStateImmediately(State::Idle);
}

void LucianAnimationController::Update(float deltaTime)
{
    if (!m_Actions) return;
    using namespace DirectX::SimpleMath;
    const bool usesRootMotion = m_State == State::RunTurn180 && m_RootMotionNodeIndex >= 0;
    if (usesRootMotion && !m_RootMotionInitialized)
    {
        const Matrix root = m_Animator.GetNodeModelMatrix(m_RootMotionNodeIndex);
        m_RootMotionAnchor = m_PreviousRootPosition = root.Translation();
        m_PreviousRootYaw = GetYaw(root);
        m_RootMotionInitialized = true;
    }
    m_Animator.Update(deltaTime);
    m_RootMotionDelta = {};
    if (usesRootMotion)
    {
        const Matrix root = m_Animator.GetNodeModelMatrix(m_RootMotionNodeIndex);
        const Vector3 position = root.Translation();
        const float yaw = GetYaw(root);
        m_RootMotionDelta.Translation = position - m_PreviousRootPosition;
        m_RootMotionDelta.Translation.y = 0.0f;
        m_RootMotionDelta.Yaw = std::remainder(yaw - m_PreviousRootYaw, DirectX::XM_2PI);
        m_PreviousRootPosition = position;
        m_PreviousRootYaw = yaw;
        m_RootYaw += m_RootMotionDelta.Yaw;
        // Actor に渡した水平移動と旋回を Hips から除き、局所アニメーションを保つ。
        Matrix correctedRoot = root * Matrix::CreateRotationY(-m_RootYaw);
        correctedRoot.Translation({m_RootMotionAnchor.x, position.y, m_RootMotionAnchor.z});
        m_Animator.ModifyLocalPose([&](const Skeleton& skeleton, std::vector<Matrix>& pose)
        {
            const int parent = skeleton.Nodes[m_RootMotionNodeIndex].ParentIndex;
            const Matrix parentModel = parent >= 0 ? m_Animator.GetNodeModelMatrix(parent) : skeleton.RootInverse;
            pose[m_RootMotionNodeIndex] = correctedRoot * parentModel.Invert();
        });
    }
    else if (m_Actions->Find(m_State)->ModelYawOffsetDegrees != 0.0f)
    {
        // この素材の 90 度の向き補正はモデル空間で行い、Actor の向きは変更しない。
        const Matrix correction = Matrix::CreateRotationY(DirectX::XMConvertToRadians(m_Actions->Find(m_State)->ModelYawOffsetDegrees) * m_Animator.GetBlendProgress());
        m_Animator.ModifyLocalPose([&](const Skeleton& skeleton, std::vector<Matrix>& pose)
        {
            const Matrix localCorrection = skeleton.RootInverse * correction * skeleton.RootInverse.Invert();
            for (std::size_t i = 0; i < pose.size(); ++i)
                if (skeleton.Nodes[i].ParentIndex < 0) pose[i] *= localCorrection;
        });
    }
}

LucianAnimationController::RootMotionDelta LucianAnimationController::ConsumeRootMotionDelta()
{
    return std::exchange(m_RootMotionDelta, RootMotionDelta{});
}

void LucianAnimationController::RebaseBlendSource(const DirectX::SimpleMath::Matrix& modelTransform)
{
    m_Animator.RebaseBlendSource(modelTransform);
}

void LucianAnimationController::ResetRootMotion()
{
    m_RootMotionInitialized = false;
    m_RootYaw = 0.0f;
    m_RootMotionDelta = {};
}

void LucianAnimationController::ApplyFootIK(bool isGrounded, const Transform& transform,
    const StageCollisionData& stageCollision)
{
    if (!isGrounded || !m_FootIK.IsInitialized() || !m_Actions || !m_Actions->Find(m_State)->FootIKEnabled) return;
    const auto actorWorld = transform.GetWorldMatrix();
    const float downwardReach = m_Actions->Find(m_State)->FootIKDownwardReach;
    m_Animator.ModifyLocalPose([&](const Skeleton& skeleton,
        std::vector<DirectX::SimpleMath::Matrix>& localPose)
    {
        m_FootIK.Apply(skeleton, localPose, actorWorld, stageCollision, downwardReach);
    });
}

std::span<const AnimationEvent> LucianAnimationController::GetTriggeredEvents() const
{
    // 未実装。Animator が今回通過したイベントだけを列挙する。音声再生は本体が担当する。
    return {};
}

void LucianAnimationController::RefreshPlaybackSettings()
{
    if (m_Actions) m_Animator.SetPlaybackSettings(GetLooping(m_State), GetPlaybackSpeed(m_State));
}

bool LucianAnimationController::TransitionTo(State state)
{
    if (!HasState(state)) return false;
    return TransitionTo(state, m_Actions->Find(state)->BlendSeconds);
}

bool LucianAnimationController::TransitionTo(State state, float blendSeconds)
{
    if (!HasState(state)) return false;
    if (state == m_State) return true;
    // 補正済みの姿勢を混合元に固定し、元クリップの Root Motion を再サンプリングしない。
    const bool freezeSourcePose = m_State == State::RunTurn180 || m_Actions->Find(m_State)->ModelYawOffsetDegrees != 0.0f;
    m_Animator.BlendTo(GetClip(state), blendSeconds, GetLooping(state), GetPlaybackSpeed(state), freezeSourcePose);
    m_State = state;
    ResetRootMotion();
    return true;
}

bool LucianAnimationController::PlayStateImmediately(State state)
{
    if (!HasState(state)) return false;
    m_Animator.Play(GetClip(state), GetLooping(state), GetPlaybackSpeed(state));
    m_State = state;
    ResetRootMotion();
    return true;
}

bool LucianAnimationController::HasState(State state) const
{
    return GetClip(state) != nullptr;
}

std::shared_ptr<const AnimationClip> LucianAnimationController::GetClip(State state) const
{
    return IsValid(state) ? m_Clips[static_cast<std::size_t>(state)] : nullptr;
}

const char* LucianAnimationController::GetStateName(State state)
{
    return IsValid(state) ? kStateNames[static_cast<std::size_t>(state)] : "Unknown";
}

bool LucianAnimationController::GetLooping(State state) const
{
    const auto* settings = m_Actions ? m_Actions->Find(state) : nullptr;
    return settings && settings->Loop;
}

float LucianAnimationController::GetPlaybackSpeed(State state) const
{
    const auto* settings = m_Actions ? m_Actions->Find(state) : nullptr;
    return settings ? settings->PlaybackSpeed : 1.0f;
}

float LucianAnimationController::GetDurationSeconds(State state) const
{
    const auto clip = GetClip(state);
    const float speed = GetPlaybackSpeed(state);
    return clip && clip->TicksPerSecond > 0.0 && speed > 0.0f
        ? static_cast<float>(clip->Duration / (clip->TicksPerSecond * speed)) : 0.0f;
}
