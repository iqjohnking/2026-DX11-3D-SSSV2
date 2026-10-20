#include "LucianAnimationController.h"

#include <algorithm>
#include <utility>
#include <cmath>
#include <filesystem>
#include "ResourceManager.h"
#include "Transform.h"

bool LucianAnimationDefinition::IsValid() const
{
    const LucianAnimationDefinition& settings = *this;
    if (settings.AnimationFile.empty() || !std::isfinite(settings.PlaybackSpeed) || settings.PlaybackSpeed <= 0.0f ||
        !std::isfinite(settings.BlendSeconds) || settings.BlendSeconds < 0.0f ||
        !std::isfinite(settings.StartNormalizedTime) || !std::isfinite(settings.HoldNormalizedTime) ||
        settings.StartNormalizedTime < 0.0f || settings.StartNormalizedTime >= settings.HoldNormalizedTime ||
        settings.HoldNormalizedTime > 1.0f || (settings.Loop && settings.HoldNormalizedTime < 1.0f) ||
        !std::isfinite(settings.FootIKSearchDown) || settings.FootIKSearchDown < 0.0f ||
        !std::isfinite(settings.FootIKContactRange) || settings.FootIKContactRange < 0.0f ||
        !std::isfinite(settings.ModelYawOffsetDegrees)) return false;
    for (const AnimationEventMarker& event : settings.Events)
        if (!std::isfinite(event.NormalizedTime) || event.NormalizedTime < 0.0 ||
            event.NormalizedTime > 1.0 || event.Name.empty()) return false;
    return true;
}

namespace
{
    using State = LucianAnimationController::State;

    FootIK::RigDefinition MakeLucianFootIKRig()
    {
        FootIK::RigDefinition rig;
        rig.LeftUpperLeg = "UpperLeg.L";
        rig.LeftLowerLeg = "LowerLeg.L";
        rig.LeftFoot = "Foot.L";
        rig.LeftToes = "Toes.L";
        rig.RightUpperLeg = "UpperLeg.R";
        rig.RightLowerLeg = "LowerLeg.R";
        rig.RightFoot = "Foot.R";
        rig.RightToes = "Toes.R";
        rig.ToesUpAxisLocal = DirectX::SimpleMath::Vector3(0.0f, -0.1f, -1.0f);
        return rig;
    }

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

bool LucianAnimationController::Initialize(
    const std::string& modelPath,
    const Skeleton& skeleton,
    const LucianAnimationDefinitionSet& animations,
    const FootIK::Settings& footIK,
    std::string& error)
{
    error.clear();
    LucianAnimationController next;
    std::array<std::shared_ptr<const AnimationClip>, kStateCount> clips;
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    for (std::size_t i = 0; i < kStateCount; ++i)
    {
        const LucianAnimationDefinition* definition = animations.Find(static_cast<State>(i));
        if (!definition || !definition->IsValid())
        {
            error = "Lucian animation definition is invalid.";
            return false;
        }
        const std::string path = std::string("assets/model/DrHeart_Lucian_SF/") + definition->AnimationFile;
        clips[i] = resources->LoadAnimationClip(modelPath, path, error);
        if (!clips[i])
        {
            error = std::string("Lucian animation ") + GetStateName(static_cast<State>(i)) + ": " + error;
            return false;
        }
    }
    if (!next.m_Animator.Initialize(skeleton))
    {
        error = "Lucian skeleton is invalid.";
        return false;
    }
    // 数値の誤りを骨格の問題として報告しないよう、先に設定を確認する。
    if (!footIK.IsValid())
    {
        error = "Lucian Foot IK settings are out of range.";
        return false;
    }
    if (!next.m_FootIK.Initialize(skeleton, MakeLucianFootIKRig(), footIK))
    {
        error = "Lucian skeleton is missing a valid Foot IK leg chain.";
        return false;
    }
    next.m_RootMotionNodeIndex = skeleton.FindNodeIndex("Hips");
    if (next.m_RootMotionNodeIndex < 0)
    {
        error = "Lucian skeleton is missing the Hips node required for RunTurn180.";
        return false;
    }
    next.m_Clips = std::move(clips);
    next.m_AnimationDefinitions = &animations;
#if defined(_DEBUG)
    next.m_Previewing = false;
#endif
    next.m_Transitions.ResetAll();
    std::string settingsPath, settingsError;
    std::error_code fileError;
    if (ResourceManager::ResolvePath(LucianAnimationTransitions::kDefaultPath, settingsPath, settingsError) &&
        std::filesystem::exists(std::filesystem::path(std::u8string(settingsPath.begin(), settingsPath.end())), fileError) &&
        !next.LoadTransitionSettings(settingsPath, settingsError)) OutputDebugStringA((settingsError + "\n").c_str());
    if (!next.PlayStateImmediately(State::Idle)) return false;
    *this = std::move(next);
    return true;
}

void LucianAnimationController::Update(float deltaTime)
{
    if (!m_AnimationDefinitions) return;
    if (IsPreviewing()) TryStartPendingTransition();
    const LucianAnimationDefinition* definition = m_AnimationDefinitions->Find(m_State);
    if (!definition) return;
    const LucianAnimationDefinition& playback = *definition;
    if (!playback.Loop && playback.HoldNormalizedTime < 1.0f)
    {
        const float remainingSeconds = std::max(playback.HoldNormalizedTime - GetNormalizedTime(), 0.0f) *
            GetDurationSeconds(m_State);
        deltaTime = std::min(deltaTime, remainingSeconds);
    }
    if (m_Pending)
    {
        // ループが 0 に戻っても、今回の要求が通過した終了位置を失わない。
        const float duration = GetDurationSeconds(m_State);
        const float advance = (duration > 0.0f && std::isfinite(deltaTime)) ? std::max(deltaTime, 0.0f) / duration : 0.0f;
        m_Pending->SourceProgress = std::max(m_Pending->SourceProgress, GetNormalizedTime() + advance);
    }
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
    if (!IsPreviewing())
    {
        const std::span<const AnimationPlaybackEvent> events = m_Animator.GetTriggeredEvents();
        m_TriggeredEvents.insert(m_TriggeredEvents.end(), events.begin(), events.end());
    }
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
    }
    CorrectPose(m_Animator, m_State);
    if (m_DisplayAnimator)
    {
        m_DisplayAnimator->Update(deltaTime);
        CorrectPose(*m_DisplayAnimator, m_DisplayState);
        if (m_DisplayAlignedToAction && m_DisplayState == m_State && !m_DisplayAnimator->IsBlending())
            m_DisplayAnimator.reset();
    }
}

void LucianAnimationController::CorrectPose(Animator& animator, State state)
{
    using namespace DirectX::SimpleMath;
    const LucianAnimationDefinition* definition = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(state) : nullptr;
    if (!definition) return;
    if (state == State::RunTurn180 && m_RootMotionInitialized)
    {
        const Matrix root = animator.GetNodeModelMatrix(m_RootMotionNodeIndex);
        const Vector3 position = root.Translation();
        // Actor に渡した水平移動と旋回を Hips から除き、局所アニメーションを保つ。
        Matrix correctedRoot = root * Matrix::CreateRotationY(-m_RootYaw);
        correctedRoot.Translation({m_RootMotionAnchor.x, position.y, m_RootMotionAnchor.z});
        animator.ModifyLocalPose([&](const Skeleton& skeleton, std::vector<Matrix>& pose)
        {
            const int parent = skeleton.Nodes[m_RootMotionNodeIndex].ParentIndex;
            const Matrix parentModel = (parent >= 0) ? animator.GetNodeModelMatrix(parent) : skeleton.RootInverse;
            pose[m_RootMotionNodeIndex] = correctedRoot * parentModel.Invert();
        });
    }
    else if (definition->ModelYawOffsetDegrees != 0.0f)
    {
        // この素材の 90 度の向き補正はモデル空間で行い、Actor の向きは変更しない。
        const Matrix correction = Matrix::CreateRotationY(DirectX::XMConvertToRadians(definition->ModelYawOffsetDegrees) * animator.GetBlendWeight());
        animator.ModifyLocalPose([&](const Skeleton& skeleton, std::vector<Matrix>& pose)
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
    RebaseEarlyBlendSource(modelTransform);
}

void LucianAnimationController::RebaseEarlyBlendSource(const DirectX::SimpleMath::Matrix& modelTransform)
{
    if (m_DisplayAnimator) m_DisplayAnimator->RebaseBlendSource(modelTransform);
}

void LucianAnimationController::ResetRootMotion()
{
    m_RootMotionInitialized = false;
    m_RootYaw = 0.0f;
    m_RootMotionDelta = {};
}

void LucianAnimationController::ApplyFootIK(
    bool isGrounded,
    const Transform& transform,
    const StageCollisionData& stageCollision)
{
    // IK が無効なフレームでは前回の描画情報を残さない。
    m_FootIKDebugLegs = {};
    const State displayState = GetDisplayState();
    if (!isGrounded || !m_FootIK.IsInitialized() || !m_AnimationDefinitions) return;
    const LucianAnimationDefinition* definition = m_AnimationDefinitions->Find(displayState);
    if (!definition || !definition->FootIKEnabled) return;
    const Matrix actorWorld = transform.GetWorldMatrix();
    const LucianAnimationDefinition& settings = *definition;
    GetPoseAnimator().ModifyLocalPose([&](
        const Skeleton& skeleton,
        std::vector<DirectX::SimpleMath::Matrix>& localPose)
    {
        m_FootIK.Apply(
            skeleton,
            localPose,
            actorWorld,
            stageCollision,
            settings.FootIKSearchDown,
            settings.FootIKContactRange,
            &m_FootIKDebugLegs);
    });
}

void LucianAnimationController::RefreshPlaybackSettings()
{
    if (!m_AnimationDefinitions) return;
    m_Animator.SetPlaybackSettings(GetLooping(m_State), GetPlaybackSpeed(m_State));
    if (m_DisplayAnimator) m_DisplayAnimator->SetPlaybackSettings(GetLooping(m_DisplayState), GetPlaybackSpeed(m_DisplayState));
}

void LucianAnimationController::PrepareEarlyTransition(std::optional<State> next)
{
    if (!next || *next == m_State || !HasState(*next))
    {
        CancelEarlyTransition();
        return;
    }
    const AnimationTransitionSettings settings = GetTransitionSettings(m_State, *next);
    if (settings.StartMode != AnimationTransitionStartMode::EarlyExitTime || GetNormalizedTime() < settings.ExitTimeStart)
    {
        CancelEarlyTransition();
        return;
    }
    if (m_DisplayAnimator && m_DisplayState == *next) return;
    const State source = GetDisplayState();
    const LucianAnimationDefinition* definition = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(source) : nullptr;
    if (!definition) { CancelEarlyTransition(); return; }
    if (!m_DisplayAnimator) m_DisplayAnimator = m_Animator;
    const bool freezeSource = source == State::RunTurn180 || definition->ModelYawOffsetDegrees != 0.0f;
    const bool freezeSourcePose = freezeSource || settings.PreserveCurrentPose;
    m_DisplayAnimator->BlendTo(
        GetClip(*next),
        settings.BlendSeconds,
        freezeSourcePose,
        settings.Curve, // 混合設定。
        GetLooping(*next),
        GetPlaybackSpeed(*next),              // 目標の再生設定。
        settings.TargetStartNormalizedTime);
    m_TransitionSource = source;
    m_DisplayState = *next;
    m_DisplayAlignedToAction = false;
}

void LucianAnimationController::CancelEarlyTransition()
{
    if (!m_DisplayAnimator || m_DisplayState == m_State) return;
    const AnimationTransitionSettings settings = GetTransitionSettings(m_State, m_DisplayState);
    m_TransitionSource = m_DisplayState;
    // 現在の表示姿勢から、正式動作の再生位置へ戻す。
    constexpr bool kFreezeSourcePose = true;
    m_DisplayAnimator->BlendTo(
        GetClip(m_State),
        settings.BlendSeconds,
        kFreezeSourcePose,
        settings.Curve,
        GetLooping(m_State),
        GetPlaybackSpeed(m_State),
        GetNormalizedTime());
    m_DisplayState = m_State;
    m_DisplayAlignedToAction = true;
}

bool LucianAnimationController::TransitionTo(State state)
{
    return RequestTransition(state, GetTransitionSettings(m_State, state));
}

bool LucianAnimationController::TransitionTo(State state, float blendSeconds)
{
    AnimationTransitionSettings settings;
    settings.BlendSeconds = blendSeconds;
    const LucianAnimationDefinition* definition = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(state) : nullptr;
    if (!definition) return false;
    settings.TargetStartNormalizedTime = definition->StartNormalizedTime;
    return RequestTransition(state, settings);
}

bool LucianAnimationController::TransitionTo(State state, const AnimationTransitionSettings& settings)
{
    return RequestTransition(state, settings);
}

AnimationTransitionSettings LucianAnimationController::GetTransitionSettings(State from, State to) const
{
    if (const std::optional<AnimationTransitionSettings> settings = m_Transitions.Find(from, to)) return *settings;
    AnimationTransitionSettings settings;
    const LucianAnimationDefinition* target = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(to) : nullptr;
    if (target)
    {
        settings.BlendSeconds = target->BlendSeconds;
        settings.TargetStartNormalizedTime = target->StartNormalizedTime;
    }
    return settings;
}

bool LucianAnimationController::RequestTransition(State state, const AnimationTransitionSettings& settings)
{
    if (!HasState(state) || !LucianAnimationTransitions::IsValid(settings)) return false;
    if (state == m_State) { CancelPendingTransition(); return true; }
    const bool sameRequest = m_Pending && m_Pending->From == m_State && m_Pending->To == state;
    const float sourceProgress = sameRequest ? std::max(GetNormalizedTime(), m_Pending->SourceProgress) : GetNormalizedTime();
    // Early は正式動作を遅らせない。プレビューだけは指定出口まで待つ。
    const bool waitsForExit = settings.StartMode == AnimationTransitionStartMode::AfterExitTime ||
        (IsPreviewing() && settings.StartMode == AnimationTransitionStartMode::EarlyExitTime);
    if (waitsForExit && sourceProgress < settings.ExitTimeStart)
    {
        m_Pending = PendingTransition{m_State, state, sourceProgress};
        return false;
    }
    return BeginTransition(state, settings);
}

bool LucianAnimationController::TryStartPendingTransition()
{
    if (!m_Pending) return false;
    if (m_Pending->From != m_State || !HasState(m_Pending->To)) { CancelPendingTransition(); return false; }
    return TransitionTo(m_Pending->To);
}

bool LucianAnimationController::BeginTransition(State state, const AnimationTransitionSettings& settings)
{
    if (!m_AnimationDefinitions) return false;
    const State source = GetDisplayState();
    const LucianAnimationDefinition* sourceDefinition = m_AnimationDefinitions->Find(source);
    const LucianAnimationDefinition* currentDefinition = m_AnimationDefinitions->Find(m_State);
    const LucianAnimationDefinition* targetDefinition = m_AnimationDefinitions->Find(state);
    if (!sourceDefinition || !currentDefinition || !targetDefinition) return false;
    CancelPendingTransition();
    // 先行表示した目標へ正式に移る際は、表示を巻き戻さない。
    if (m_DisplayAnimator && m_DisplayState != state)
    {
        const bool freezeDisplaySource = source == State::RunTurn180 || sourceDefinition->ModelYawOffsetDegrees != 0.0f;
        const bool freezeDisplayPose = freezeDisplaySource || settings.PreserveCurrentPose;
        m_DisplayAnimator->BlendTo(
            GetClip(state),
            settings.BlendSeconds,
            freezeDisplayPose,
            settings.Curve,
            GetLooping(state),
            GetPlaybackSpeed(state),
            settings.TargetStartNormalizedTime);
        m_TransitionSource = source;
        m_DisplayState = state;
        m_DisplayAlignedToAction = true;
    }
    if (!m_DisplayAnimator) m_TransitionSource = source;
    // 補正済みの姿勢を混合元に固定し、元クリップの Root Motion を再サンプリングしない。
    const bool freezeSourcePose = m_State == State::RunTurn180 || currentDefinition->ModelYawOffsetDegrees != 0.0f;
    const bool preserveSourcePose = freezeSourcePose || settings.PreserveCurrentPose;
    m_Animator.BlendTo(
        GetClip(state),
        settings.BlendSeconds,
        preserveSourcePose,
        settings.Curve,
        GetLooping(state),
        GetPlaybackSpeed(state),
        settings.TargetStartNormalizedTime,
        targetDefinition->Events);
    m_State = state;
    ResetRootMotion();
    return true;
}

bool LucianAnimationController::PlayStateImmediately(State state)
{
    const LucianAnimationDefinition* definition = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(state) : nullptr;
    if (!definition || !HasState(state)) return false;
    return PlayStateImmediately(state, definition->StartNormalizedTime);
}

bool LucianAnimationController::IsAtHoldTime() const
{
    const LucianAnimationDefinition* definition = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(m_State) : nullptr;
    return definition && GetNormalizedTime() >= definition->HoldNormalizedTime;
}

bool LucianAnimationController::PlayStateImmediately(State state, float startNormalizedTime)
{
    const LucianAnimationDefinition* definition = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(state) : nullptr;
    if (!definition || !HasState(state)) return false;
    CancelPendingTransition();
    m_DisplayAnimator.reset();
    m_Animator.Play(GetClip(state), GetLooping(state), GetPlaybackSpeed(state), startNormalizedTime, definition->Events);
    m_State = state;
    ResetRootMotion();
    return true;
}

#if defined(_DEBUG)
bool LucianAnimationController::StartPreview(State from)
{
    if (!PlayStateImmediately(from)) return false;
    m_Previewing = true;
    return true;
}

void LucianAnimationController::StopPreview(State idle)
{
    m_Previewing = false;
    PlayStateImmediately(idle);
}

void LucianAnimationController::SeekPreview(float normalizedTime)
{
    if (!m_Previewing || !std::isfinite(normalizedTime)) return;
    const LucianAnimationDefinition* definition = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(m_State) : nullptr;
    if (!definition) return;
    CancelPendingTransition();
    m_DisplayAnimator.reset();
    m_Animator.Play(GetClip(m_State), GetLooping(m_State), GetPlaybackSpeed(m_State), normalizedTime, definition->Events);
    ResetRootMotion();
    Update(0.0f);
}

#endif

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
    return LucianAnimationTransitions::GetStateName(state);
}

bool LucianAnimationController::GetLooping(State state) const
{
    const LucianAnimationDefinition* settings = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(state) : nullptr;
    return settings && settings->Loop;
}

float LucianAnimationController::GetPlaybackSpeed(State state) const
{
    const LucianAnimationDefinition* settings = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(state) : nullptr;
    return (settings) ? settings->PlaybackSpeed : 1.0f;
}

float LucianAnimationController::GetDurationSeconds(State state) const
{
    const std::shared_ptr<const AnimationClip> clip = GetClip(state);
    const float speed = GetPlaybackSpeed(state);
    return (clip && clip->TicksPerSecond > 0.0 && speed > 0.0f)
        ? static_cast<float>(clip->Duration / (clip->TicksPerSecond * speed)) : 0.0f;
}
