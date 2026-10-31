#include "Object/Character/Lucian/Animation/LucianAnimationController.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Object/Character/Lucian/Action/LucianActionSettings.h"
#include "Object/Character/Lucian/Action/LucianActionTable.h"
#include "Object/Transform.h"

#include "Resource/ResourceManager.h"

const LucianAnimationDefinition* LucianAnimationDefinitionSet::Find(LucianAnimationState state) const
{
    if (static_cast<std::size_t>(state) >= std::size(LucianActionTable::kAnimations)) return nullptr;
    return &(this->*LucianActionTable::GetAnimation(state).Definition);
}

bool LucianAnimationDefinition::IsValid() const
{
    const LucianAnimationDefinition& settings = *this;
    return !settings.AnimationFile.empty() &&
        std::isfinite(settings.FootIKSearchDown) && settings.FootIKSearchDown >= 0.0f &&
        std::isfinite(settings.FootIKContactRange) && settings.FootIKContactRange >= 0.0f &&
        std::isfinite(settings.ModelYawOffsetDegrees);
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

    std::optional<State> FindStateName(const std::string& name)
    {
        for (std::size_t index = 0; index < LucianAnimationController::kStateCount; ++index)
        {
            const State state = static_cast<State>(index);
            if (name == LucianAnimationController::GetStateName(state)) return state;
        }
        return std::nullopt;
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
    const PlaybackTable& playbacks,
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
        if (!playbacks[i].IsValid() || !definition->IsCompatible(playbacks[i]))
        {
            error = std::string("Lucian animation playback is invalid: ") + GetStateName(static_cast<State>(i));
            return false;
        }
        const std::string path = std::string(LucianAnimationDefinitionSet::kDirectory) + definition->AnimationFile;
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
    next.m_Playbacks = &playbacks;
#if defined(_DEBUG)
    next.m_IsPreviewing = false;
#endif
    // 転場の既定値は必要な素材データ。読めない場合はキャラクターを作らない。
    if (!next.m_Transitions.Load(LucianAnimationTransitions::kDefaultPath, error))
    {
        error = "Lucian animation transitions: " + error;
        return false;
    }
    if (!next.PlayStateImmediately(State::Idle)) return false;
    *this = std::move(next);
    return true;
}

void LucianAnimationController::Update(float deltaTime)
{
    if (!m_AnimationDefinitions) return;
#if defined(_DEBUG)
    if (IsPreviewing())
    {
        TryStartPreviewTransition();
    }
#endif
    const LucianAnimationDefinition* definition = m_AnimationDefinitions->Find(m_State);
    const LucianPlaybackSettings* playback = FindPlayback(m_State);
    if (!definition || !playback) return;
    RefreshPlaybackSettings();
#if defined(_DEBUG)
    if (m_PreviewPending && definition->IsLooping)
    {
        // ループが 0 に戻っても、今回の要求が通過した終了位置を失わない。
        const float duration = GetDurationSeconds(m_State);
        const float advance = (duration > 0.0f && std::isfinite(deltaTime)) ? std::max(deltaTime, 0.0f) / duration : 0.0f;
        m_PreviewPending->SourceProgress = std::max(m_PreviewPending->SourceProgress, GetNormalizedTime() + advance);
    }
#endif
    using namespace DirectX::SimpleMath;
    const bool isRootMotionUsed = !m_VictorySpeed && m_State == State::RunTurn180 && m_RootMotionNodeIndex >= 0;
    if (isRootMotionUsed && !m_IsRootMotionInitialized)
    {
        const Matrix root = m_Animator.GetNodeModelMatrix(m_RootMotionNodeIndex);
        m_RootMotionAnchor = m_PreviousRootPosition = root.Translation();
        m_PreviousRootYaw = GetYaw(root);
        m_IsRootMotionInitialized = true;
    }
    m_Animator.Update(deltaTime);
#if defined(_DEBUG)
    // 停止中のプレビューは、実際に進んだ位置だけで終了位置を判定する。
    if (m_PreviewPending && !definition->IsLooping)
    {
        m_PreviewPending->SourceProgress = std::max(m_PreviewPending->SourceProgress, GetNormalizedTime());
    }
#endif
    m_RootMotionDelta = {};
    if (isRootMotionUsed)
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
        if (m_IsDisplayAlignedToAction && m_DisplayState == m_State && !m_DisplayAnimator->IsBlending())
        {
            m_DisplayAnimator.reset();
        }
    }
}

void LucianAnimationController::CorrectPose(Animator& animator, State state)
{
    using namespace DirectX::SimpleMath;
    const LucianAnimationDefinition* definition = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(state) : nullptr;
    if (!definition) return;
    if (state == State::RunTurn180 && m_IsRootMotionInitialized)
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
                if (skeleton.Nodes[i].ParentIndex < 0)
                {
                    pose[i] *= localCorrection;
                }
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
    if (m_DisplayAnimator)
    {
        m_DisplayAnimator->RebaseBlendSource(modelTransform);
    }
}

void LucianAnimationController::ResetRootMotion()
{
    m_IsRootMotionInitialized = false;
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
    if (!definition || !definition->IsFootIKEnabled) return;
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
    m_Animator.SetPlaybackSettings(m_VictorySpeed ? false : IsLooping(m_State), m_VictorySpeed.value_or(GetPlaybackSpeed(m_State)));
    const LucianPlaybackSettings* playback = FindPlayback(m_State);
    m_Animator.SetHoldNormalizedTime(m_VictorySpeed ? 1.0f : (playback ? playback->HoldNormalizedTime : 1.0f));
    if (m_DisplayAnimator)
    {
        m_DisplayAnimator->SetPlaybackSettings(IsLooping(m_DisplayState), GetPlaybackSpeed(m_DisplayState));
        const LucianPlaybackSettings* displayPlayback = FindPlayback(m_DisplayState);
        m_DisplayAnimator->SetHoldNormalizedTime(displayPlayback ? displayPlayback->HoldNormalizedTime : 1.0f);
    }
}

void LucianAnimationController::PrepareEarlyTransition(std::optional<State> next, std::optional<float> targetStartNormalizedTime)
{
    if (!next || *next == m_State || !HasAnimationClip(*next))
    {
        CancelEarlyTransition();
        return;
    }
    AnimationTransitionSettings settings = GetTransitionSettings(m_State, *next);
    if (targetStartNormalizedTime)
    {
        settings.TargetStartNormalizedTime = *targetStartNormalizedTime;
    }
    if (settings.StartMode != AnimationTransitionStartMode::EarlyExitTime || GetNormalizedTime() < settings.ExitTimeStart)
    {
        CancelEarlyTransition();
        return;
    }
    if (m_DisplayAnimator && m_DisplayState == *next) return;
    const State source = GetDisplayState();
    const LucianAnimationDefinition* definition = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(source) : nullptr;
    if (!definition)
    {
        CancelEarlyTransition();
        return;
    }
    if (!m_DisplayAnimator)
    {
        m_DisplayAnimator = m_Animator;
    }
    const bool isFreezeSource = source == State::RunTurn180 || definition->ModelYawOffsetDegrees != 0.0f;
    const bool isSourcePoseFrozen = isFreezeSource || settings.IsCurrentPosePreserved;
    m_DisplayAnimator->BlendTo(
        GetClip(*next),
        settings.BlendSeconds,
        isSourcePoseFrozen,
        settings.Curve, // 混合設定。
        IsLooping(*next),
        GetPlaybackSpeed(*next),              // 目標の再生設定。
        settings.TargetStartNormalizedTime);
    m_TransitionSource = source;
    m_DisplayState = *next;
    m_IsDisplayAlignedToAction = false;
    RefreshPlaybackSettings();
}

void LucianAnimationController::CancelEarlyTransition()
{
    if (!m_DisplayAnimator || m_DisplayState == m_State) return;
    const AnimationTransitionSettings settings = GetTransitionSettings(m_State, m_DisplayState);
    m_TransitionSource = m_DisplayState;
    // 現在の表示姿勢から、正式動作の再生位置へ戻す。
    constexpr bool kIsSourcePoseFrozen = true;
    m_DisplayAnimator->BlendTo(
        GetClip(m_State),
        settings.BlendSeconds,
        kIsSourcePoseFrozen,
        settings.Curve,
        IsLooping(m_State),
        GetPlaybackSpeed(m_State),
        GetNormalizedTime());
    m_DisplayState = m_State;
    m_IsDisplayAlignedToAction = true;
    RefreshPlaybackSettings();
}

bool LucianAnimationController::TransitionTo(State state)
{
    return RequestTransition(state, GetTransitionSettings(m_State, state));
}

bool LucianAnimationController::TransitionTo(State state, const AnimationTransitionSettings& settings)
{
    return RequestTransition(state, settings);
}

bool LucianAnimationController::RestartTransition(State state, const AnimationTransitionSettings& settings)
{
    if (state != m_State)
    {
        return TransitionTo(state, settings);
    }
    if (!HasAnimationClip(state) || !LucianAnimationTransitions::IsValid(settings)) return false;
    return BeginTransition(state, settings);
}

AnimationTransitionSettings LucianAnimationController::GetTransitionSettings(State from, State to) const
{
    if (const std::optional<AnimationTransitionSettings> settings = m_Transitions.Find(from, to))
    {
        return *settings;
    }
    // 個別の転場設定がなければ転場の既定値を使い、開始位置だけは動作の再生方法に従う。
    AnimationTransitionSettings settings = m_Transitions.GetDefaults();
    if (const LucianPlaybackSettings* playback = FindPlayback(to))
    {
        settings.TargetStartNormalizedTime = playback->StartNormalizedTime;
    }
    return settings;
}

// 正式な転場は待たずに始める。開始の時機は動作側が決める。
bool LucianAnimationController::RequestTransition(State state, const AnimationTransitionSettings& settings)
{
    if (!HasAnimationClip(state) || !LucianAnimationTransitions::IsValid(settings)) return false;
    if (state == m_State)
    {
        CancelPreviewTransition();
        return true;
    }
#if defined(_DEBUG)
    // プレビューだけは Early の出口まで待ち、実ゲームで先行表示が始まる位置を確認できるようにする。
    if (IsPreviewing() && settings.StartMode == AnimationTransitionStartMode::EarlyExitTime)
    {
        const bool isSameRequest = m_PreviewPending && m_PreviewPending->From == m_State && m_PreviewPending->To == state;
        const float sourceProgress = isSameRequest ?
            std::max(GetNormalizedTime(), m_PreviewPending->SourceProgress) : GetNormalizedTime();
        if (sourceProgress < settings.ExitTimeStart)
        {
            m_PreviewPending = PreviewTransition{m_State, state, sourceProgress};
            return false;
        }
    }
#endif
    return BeginTransition(state, settings);
}

#if defined(_DEBUG)
bool LucianAnimationController::TryStartPreviewTransition()
{
    if (!m_PreviewPending) return false;
    if (m_PreviewPending->From != m_State || !HasAnimationClip(m_PreviewPending->To))
    {
        CancelPreviewTransition();
        return false;
    }
    return TransitionTo(m_PreviewPending->To);
}
#endif

bool LucianAnimationController::BeginTransition(State state, const AnimationTransitionSettings& settings)
{
    if (!m_AnimationDefinitions) return false;
    m_VictorySpeed.reset();
    const State source = GetDisplayState();
    const LucianAnimationDefinition* sourceDefinition = m_AnimationDefinitions->Find(source);
    const LucianAnimationDefinition* currentDefinition = m_AnimationDefinitions->Find(m_State);
    const LucianPlaybackSettings* targetPlayback = FindPlayback(state);
    if (!sourceDefinition || !currentDefinition || !targetPlayback) return false;
    CancelPreviewTransition();
    // 先行表示した目標へ正式に移る際は、表示を巻き戻さない。同じ状態の再開は表示も混合し直す。
    if (m_DisplayAnimator && (m_DisplayState != state || m_State == state))
    {
        const bool isDisplaySourceFrozen = source == State::RunTurn180 || sourceDefinition->ModelYawOffsetDegrees != 0.0f;
        const bool isDisplayPoseFrozen = isDisplaySourceFrozen || settings.IsCurrentPosePreserved;
        m_DisplayAnimator->BlendTo(
            GetClip(state),
            settings.BlendSeconds,
            isDisplayPoseFrozen,
            settings.Curve,
            IsLooping(state),
            GetPlaybackSpeed(state),
            settings.TargetStartNormalizedTime);
        m_TransitionSource = source;
        m_DisplayState = state;
        m_IsDisplayAlignedToAction = true;
    }
    if (!m_DisplayAnimator)
    {
        m_TransitionSource = source;
    }
    // 補正済みの姿勢を混合元に固定し、元クリップの Root Motion を再サンプリングしない。
    const bool isSourcePoseFrozen = m_State == State::RunTurn180 || currentDefinition->ModelYawOffsetDegrees != 0.0f;
    const bool isSourcePosePreserved = isSourcePoseFrozen || settings.IsCurrentPosePreserved;
    m_Animator.BlendTo(
        GetClip(state),
        settings.BlendSeconds,
        isSourcePosePreserved,
        settings.Curve,
        IsLooping(state),
        GetPlaybackSpeed(state),
        settings.TargetStartNormalizedTime);
    m_State = state;
    RefreshPlaybackSettings();
    ResetRootMotion();
    return true;
}

bool LucianAnimationController::PlayStateImmediately(State state)
{
    const LucianPlaybackSettings* playback = FindPlayback(state);
    if (!playback || !HasAnimationClip(state)) return false;
    return PlayStateImmediately(state, playback->StartNormalizedTime);
}

bool LucianAnimationController::IsAtHoldTime() const
{
    const LucianPlaybackSettings* playback = FindPlayback(m_State);
    // 停止位置への接近は float と double の換算を挟むため、わずかな手前で止まっても到達とみなす。
    return playback && GetNormalizedTime() + 1.0e-5f >= playback->HoldNormalizedTime;
}

bool LucianAnimationController::PlayStateImmediately(State state, float startNormalizedTime)
{
    m_VictorySpeed.reset();
    const LucianPlaybackSettings* playback = FindPlayback(state);
    if (!m_AnimationDefinitions || !playback || !HasAnimationClip(state)) return false;
    CancelPreviewTransition();
    m_DisplayAnimator.reset();
    m_Animator.Play(GetClip(state), IsLooping(state), GetPlaybackSpeed(state), startNormalizedTime);
    m_State = state;
    RefreshPlaybackSettings();
    ResetRootMotion();
    return true;
}

#if defined(_DEBUG)
bool LucianAnimationController::StartPreview(State from)
{
    if (!PlayStateImmediately(from)) return false;
    m_IsPreviewing = true;
    return true;
}

void LucianAnimationController::StopPreview(State idle)
{
    m_IsPreviewing = false;
    PlayStateImmediately(idle);
}

void LucianAnimationController::SeekPreview(float normalizedTime)
{
    if (!m_IsPreviewing || !std::isfinite(normalizedTime)) return;
    const LucianPlaybackSettings* playback = FindPlayback(m_State);
    if (!playback) return;
    CancelPreviewTransition();
    m_DisplayAnimator.reset();
    m_Animator.Play(GetClip(m_State), IsLooping(m_State), GetPlaybackSpeed(m_State), normalizedTime);
    ResetRootMotion();
    Update(0.0f);
}

#endif

bool LucianAnimationController::HasAnimationClip(State state) const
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

bool LucianAnimationController::IsLooping(State state) const
{
    const LucianAnimationDefinition* settings = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(state) : nullptr;
    return settings && settings->IsLooping;
}

float LucianAnimationController::GetPlaybackSpeed(State state) const
{
    const LucianPlaybackSettings* playback = FindPlayback(state);
    return (playback) ? playback->PlaybackSpeed : 1.0f;
}

const LucianPlaybackSettings* LucianAnimationController::FindPlayback(State state) const
{
    return (m_Playbacks && IsValid(state)) ? &(*m_Playbacks)[static_cast<std::size_t>(state)] : nullptr;
}

float LucianAnimationController::GetDurationSeconds(State state) const
{
    const std::shared_ptr<const AnimationClip> clip = GetClip(state);
    const float speed = GetPlaybackSpeed(state);
    return (clip && clip->TicksPerSecond > 0.0 && speed > 0.0f)
        ? static_cast<float>(clip->Duration / (clip->TicksPerSecond * speed)) : 0.0f;
}

// クリップを読んだ後にしか分からない長さを検証する。段階時計と同じ計算を使う。
bool LucianAnimationController::ValidateActionEvents(const LucianActionSettingsSet& actions, std::string& error) const
{
    for (const LucianActionSettings* action : actions.GetAllActions())
    {
        for (std::size_t phaseIndex = 0; phaseIndex < action->Phases.size(); ++phaseIndex)
        {
            const LucianActionPhaseSettings& phase = action->Phases[phaseIndex];
            const std::shared_ptr<const AnimationClip> clip = GetClip(phase.Animation);
            if (!clip || clip->Duration <= 0.0 || clip->TicksPerSecond <= 0.0)
            {
                error = "events: animation clip must have a positive duration.";
                return false;
            }
            const float fullSeconds = static_cast<float>(clip->Duration / clip->TicksPerSecond);
            const float duration = phase.GetDurationSeconds(fullSeconds);
            const bool isTimed = phase.End == LucianPhaseEnd::Animation || phase.End == LucianPhaseEnd::Time;
            const bool isContinuedClip = phaseIndex > 0 && action->Phases[phaseIndex - 1].Animation == phase.Animation;
            for (std::size_t index = 0; index < action->Events.size(); ++index)
            {
                const LucianActionEventDefinition& event = action->Events[index];
                if (event.Phase && *event.Phase != phase.Name)
                {
                    continue;
                }
                bool isUnreachable = isTimed && event.TimeBasis == LucianEventTime::PhaseSeconds && event.Time > duration + 1.0e-6f;
                if (isTimed && !isContinuedClip && event.TimeBasis == LucianEventTime::ClipRatio)
                {
                    const float seconds = (event.Time - phase.Playback.StartNormalizedTime) * fullSeconds / phase.Playback.PlaybackSpeed;
                    isUnreachable = seconds > duration + 1.0e-6f;
                }
                if (isUnreachable)
                {
                    const char* key = (event.TimeBasis == LucianEventTime::PhaseSeconds) ? "atPhaseSeconds" : "atClipRatio";
                    error = "events[" + std::to_string(index) + "]." + key + " exceeds the phase duration (animation " + GetStateName(phase.Animation) + ").";
                    return false;
                }
            }
        }
    }
    return true;
}

bool LucianAnimationController::IsVictoryAnimationAvailable(const std::string& name) const
{
    const std::optional<State> state = FindStateName(name);
    return state && HasAnimationClip(*state);
}

bool LucianAnimationController::PlayVictory(const std::string& name, float blendSeconds, float speed)
{
    const std::optional<State> state = FindStateName(name);
    if (!state || !HasAnimationClip(*state) || !std::isfinite(blendSeconds) || blendSeconds < 0.0f || !std::isfinite(speed) || speed <= 0.0f) return false;
    m_DisplayAnimator.reset();
    CancelPreviewTransition();
    ResetRootMotion();
    m_State = *state;
#if defined(_DEBUG)
    m_IsPreviewing = false;
#endif
    m_VictorySpeed = speed;
    // 通常動作のループ設定は変えず、演出中の一回だけ最後まで再生する。
    m_Animator.BlendTo(GetClip(*state), blendSeconds, true, Animator::BlendCurve::SmoothStep, false, speed, 0.0f);
    m_Animator.SetHoldNormalizedTime(1.0f);
    return true;
}
