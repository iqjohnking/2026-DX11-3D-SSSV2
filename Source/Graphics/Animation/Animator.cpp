#include "Graphics/Animation/Animator.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Graphics/Animation/SkinningConstants.h"

using namespace DirectX::SimpleMath;

namespace
{
    void AdvanceTime(double& time, const AnimationClip& clip, float deltaTime, bool isLooping, float speed)
    {
        time += static_cast<double>(deltaTime) * clip.TicksPerSecond * speed;
        if (clip.Duration > 0.0)
        {
            time = isLooping ? std::fmod(time, clip.Duration) : std::min(time, clip.Duration);
        }
    }

    Matrix BlendLocalMatrix(const Matrix& source, const Matrix& target, float weight)
    {
        const AnimationTransform from = AnimationClip::DecomposeLocalMatrix(source);
        const AnimationTransform to = AnimationClip::DecomposeLocalMatrix(target);
        Quaternion rotation = Quaternion::Slerp(from.Rotation, to.Rotation, weight);
        rotation.Normalize();
        return Matrix::CreateScale(Vector3::Lerp(from.Scale, to.Scale, weight)) *
               Matrix::CreateFromQuaternion(rotation) *
               Matrix::CreateTranslation(Vector3::Lerp(from.Position, to.Position, weight));
    }
}

// ===== 準備 =====

bool Animator::Initialize(const Skeleton& skeleton)
{
    if (skeleton.Nodes.empty() || skeleton.Bones.empty() || skeleton.Bones.size() > SkinningConstants::kMaxBones)
    {
        return false;
    }
    for (std::size_t i = 0; i < skeleton.Nodes.size(); ++i)
    {
        if (skeleton.Nodes[i].ParentIndex < -1 || skeleton.Nodes[i].ParentIndex >= static_cast<int>(i))
        {
            return false;
        }
    }
    for (const SkeletonBone& bone : skeleton.Bones)
    {
        if (bone.NodeIndex < 0 || static_cast<std::size_t>(bone.NodeIndex) >= skeleton.Nodes.size())
        {
            return false;
        }
    }
    m_Skeleton = &skeleton;
    m_Clock.Clip.reset();
    m_Clock.Time = 0.0;
    m_Clock.HoldNormalizedTime = 1.0f;
    m_SourceClip.reset();
    m_SourceLocals.clear();
    m_SourceModelPose.clear();
    m_BlendTime = m_BlendDuration = 0.0f;
    m_FallbackLocals.clear();
    for (const SkeletonNode& node : skeleton.Nodes)
    {
        m_FallbackLocals.push_back(node.Local);
    }
    m_Globals.resize(skeleton.Nodes.size());
    m_BoneMatrices.assign(SkinningConstants::kMaxBones, Matrix::Identity);
    Update(0.0f);
    return true;
}

void AnimationPlaybackClock::SetPlaybackSettings(bool isLooping, float speed)
{
    IsLooping = isLooping;
    Speed = std::isfinite(speed) ? std::max(speed, 0.0f) : 0.0f;
}

void AnimationPlaybackClock::SetHoldNormalizedTime(float normalizedTime)
{
    HoldNormalizedTime = std::isfinite(normalizedTime) ? std::clamp(normalizedTime, 0.0f, 1.0f) : 1.0f;
}

void Animator::SetPlaybackSettings(bool isLooping, float speed)
{
    m_Clock.SetPlaybackSettings(isLooping, speed);
}

void Animator::SetHoldNormalizedTime(float normalizedTime)
{
    m_Clock.SetHoldNormalizedTime(normalizedTime);
}

// ===== 開始 =====

void AnimationPlaybackClock::Play(std::shared_ptr<const AnimationClip> clip, bool isLooping, float speed, float startNormalizedTime)
{
    Clip = std::move(clip);
    Time = 0.0;
    HoldNormalizedTime = 1.0f;
    SetPlaybackSettings(isLooping, speed);
    if (Clip && std::isfinite(startNormalizedTime))
    {
        Time = Clip->Duration * std::clamp(startNormalizedTime, 0.0f, 1.0f);
    }
    Advance(0.0f);
}

void Animator::Play(
    std::shared_ptr<const AnimationClip> clip,
    bool isLooping,
    float speed,
    float startNormalizedTime,
    std::span<const AnimationEventMarker> events)
{
    m_SourceClip.reset();
    m_SourceLocals.clear();
    m_SourceModelPose.clear();
    m_BlendTime = m_BlendDuration = 0.0f;
    m_Clock.Play(std::move(clip), isLooping, speed, startNormalizedTime);
    BeginEventPlayback(events);
    Update(0.0f);
}

// ===== 毎フレーム =====

void Animator::Update(float deltaTime)
{
    m_TriggeredEvents.clear();
    if (!m_Skeleton)
    {
        m_Clock.Step = {};
        return;
    }

    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    if (m_Clock.Clip)
    {
        const double startTime = m_Clock.Time;
        CollectEvents(startTime, m_Clock.Advance(safeDeltaTime));
        m_Clock.Clip->SampleLocalMatrices(m_Clock.Time, m_FallbackLocals, m_Locals);
    }
    else
    {
        m_Locals = m_FallbackLocals;
    }
    if (IsBlending())
    {
        if (m_SourceClip)
        {
            AdvanceTime(m_SourceTime, *m_SourceClip, safeDeltaTime, m_IsSourceLooping, m_SourceSpeed);
            m_SourceClip->SampleLocalMatrices(m_SourceTime, m_FallbackLocals, m_SourceLocals);
        }
        m_BlendTime = std::min(m_BlendTime + safeDeltaTime, m_BlendDuration);
        const float weight = GetBlendWeight();
        if (weight < 1.0f)
        {
            if (m_SourceModelPose.empty())
            {
                for (std::size_t i = 0; i < m_Locals.size(); ++i)
                {
                    m_Locals[i] = BlendLocalMatrix(m_SourceLocals[i], m_Locals[i], weight);
                }
            }
            else
            {
                std::vector<Matrix> targetGlobals(m_Locals.size());
                std::vector<Matrix> blendedModels(m_Locals.size());
                for (std::size_t i = 0; i < m_Locals.size(); ++i)
                {
                    const int parent = m_Skeleton->Nodes[i].ParentIndex;
                    targetGlobals[i] = (parent >= 0) ? m_Locals[i] * targetGlobals[parent] : m_Locals[i];
                    blendedModels[i] = BlendLocalMatrix(
                        m_SourceModelPose[i],
                        targetGlobals[i] * m_Skeleton->RootInverse,
                        weight);
                }
                const Matrix root = m_Skeleton->RootInverse.Invert();
                for (std::size_t i = 0; i < m_Locals.size(); ++i)
                {
                    const int parent = m_Skeleton->Nodes[i].ParentIndex;
                    m_Locals[i] = (parent >= 0) ? blendedModels[i] * blendedModels[parent].Invert() :
                        blendedModels[i] * root;
                }
            }
        }
        else
        {
            m_SourceClip.reset();
            m_SourceLocals.clear();
            m_SourceModelPose.clear();
            m_BlendTime = m_BlendDuration = 0.0f;
        }
    }
    RebuildPoseMatrices();
    if (safeDeltaTime > 0.0f && IsPlaybackFinished() && !m_IsFinishedEventSent)
    {
        m_TriggeredEvents.push_back({m_PlaybackId, AnimationPlaybackEventKind::Finished, {}});
        m_IsFinishedEventSent = true;
    }
}

// ===== 細部 =====

double AnimationPlaybackClock::Advance(float deltaTime)
{
    Step = {};
    if (!Clip) return 0.0;

    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    double advanceTicks = static_cast<double>(safeDeltaTime) * Clip->TicksPerSecond * Speed;
    if (Clip->Duration > 0.0)
    {
        Step.StartClipRatio = Time / Clip->Duration;
        Step.RequestedClipAdvance = advanceTicks / Clip->Duration;
        Step.AdvanceClipRatio = IsLooping ? Step.RequestedClipAdvance :
            std::min(Step.RequestedClipAdvance, std::max(static_cast<double>(HoldNormalizedTime) - Step.StartClipRatio, 0.0));
    }
    if (!IsLooping && HoldNormalizedTime < 1.0f)
    {
        // 目標だけを止める。混合時間と混合元は Animator 側で止めずに進める。
        advanceTicks = std::min(advanceTicks, std::max(Clip->Duration * HoldNormalizedTime - Time, 0.0));
        Time += advanceTicks;
        return advanceTicks;
    }
    AdvanceTime(Time, *Clip, safeDeltaTime, IsLooping, Speed);
    return advanceTicks;
}

float AnimationPlaybackClock::GetNormalizedTime() const
{
    if (Clip && Clip->Duration > 0.0)
    {
        return static_cast<float>(std::clamp(Time / Clip->Duration, 0.0, 1.0));
    }
    return 0.0f;
}

bool AnimationPlaybackClock::IsHeld() const
{
    return Clip && !IsLooping && HoldNormalizedTime < 1.0f && Time >= Clip->Duration * HoldNormalizedTime;
}

void Animator::BlendTo(
    std::shared_ptr<const AnimationClip> clip,
    float blendSeconds,
    bool isSourcePoseFrozen,
    BlendCurve curve,
    bool isLooping,
    float speed,
    float targetStartNormalizedTime,
    std::span<const AnimationEventMarker> events)
{
    if (!m_Skeleton) return;

    if (!m_Clock.Clip || !clip || !std::isfinite(blendSeconds) || blendSeconds <= 0.0f)
    {
        Play(std::move(clip), isLooping, speed, targetStartNormalizedTime, events);
        return;
    }
    // 混合を割り込む場合は、現在見えている姿勢を始点として保持する。
    m_SourceClip = (IsBlending() || isSourcePoseFrozen || m_Clock.IsHeld()) ? nullptr : m_Clock.Clip;
    m_SourceLocals.clear();
    m_SourceModelPose.clear();
    if (m_SourceClip)
    {
        m_SourceLocals = m_Locals;
    }
    else
    {
        m_SourceModelPose.reserve(m_Globals.size());
        for (const Matrix& global : m_Globals)
        {
            m_SourceModelPose.push_back(global * m_Skeleton->RootInverse);
        }
    }
    m_SourceTime = m_Clock.Time;
    m_SourceSpeed = m_Clock.Speed;
    m_IsSourceLooping = m_Clock.IsLooping;
    m_Clock.Play(std::move(clip), isLooping, speed, targetStartNormalizedTime);
    m_BlendTime = 0.0f;
    m_BlendDuration = blendSeconds;
    m_BlendCurve = curve;
    BeginEventPlayback(events);
    Update(0.0f);
}

void Animator::BeginEventPlayback(std::span<const AnimationEventMarker> events)
{
    ++m_PlaybackId;
    m_TriggeredEvents.clear();
    m_EventMarkers.assign(events.begin(), events.end());
    const AnimationClip* clip = m_Clock.Clip.get();
    if (events.empty() && clip && clip->Duration > 0.0)
    {
        for (const AnimationEvent& event : clip->Events)
        {
            m_EventMarkers.push_back({event.Time / clip->Duration, event.Name, AnimationEventRepeat::EachLoop});
        }
    }
    std::erase_if(
        m_EventMarkers,
        [](const AnimationEventMarker& event)
    {
        return !std::isfinite(event.ClipRatio) || event.ClipRatio < 0.0 ||
            event.ClipRatio > 1.0 || event.Name.empty();
    });
    std::stable_sort(
        m_EventMarkers.begin(),
        m_EventMarkers.end(),
        [](const AnimationEventMarker& a, const AnimationEventMarker& b)
    { return a.ClipRatio < b.ClipRatio; });
    m_EventFired.assign(m_EventMarkers.size(), false);
    m_IsStartEventsIncluded = true;
    m_IsFinishedEventSent = false;
}

void Animator::CollectEvents(double startTime, double advanceTicks)
{
    const AnimationClip* clip = m_Clock.Clip.get();
    if (!clip || clip->Duration <= 0.0 || advanceTicks <= 0.0) return;

    double start = startTime;
    double remaining = advanceTicks;
    bool isStartIncluded = m_IsStartEventsIncluded;
    do
    {
        const double end = std::min(start + remaining, clip->Duration);
        for (std::size_t index = 0; index < m_EventMarkers.size(); ++index)
        {
            const AnimationEventMarker& marker = m_EventMarkers[index];
            if (m_EventFired[index] && marker.Repeat == AnimationEventRepeat::Once)
            {
                continue;
            }
            const double time = marker.ClipRatio * clip->Duration;
            if ((time > start || (isStartIncluded && time == start)) && time <= end)
            {
                m_EventFired[index] = true;
                m_TriggeredEvents.push_back({m_PlaybackId, AnimationPlaybackEventKind::Marker, marker.Name, marker.Playback});
            }
        }
        remaining -= end - start;
        if (!m_Clock.IsLooping || end < clip->Duration)
        {
            break;
        }
        start = 0.0;
        isStartIncluded = true;
        // ちょうどループ境界に着いた場合も、次周期の 0 イベントを一度だけ返す。
        if (remaining == 0.0)
        {
            for (std::size_t index = 0; index < m_EventMarkers.size(); ++index)
            {
                const AnimationEventMarker& marker = m_EventMarkers[index];
                if (marker.ClipRatio != 0.0 || (m_EventFired[index] && marker.Repeat == AnimationEventRepeat::Once))
                {
                    continue;
                }
                m_EventFired[index] = true;
                m_TriggeredEvents.push_back({m_PlaybackId, AnimationPlaybackEventKind::Marker, marker.Name, marker.Playback});
            }
        }
    } while (remaining > 0.0);
    m_IsStartEventsIncluded = false;
}

void Animator::RebaseBlendSource(const Matrix& modelTransform)
{
    for (Matrix& model : m_SourceModelPose)
    {
        model *= modelTransform;
    }
}

Matrix Animator::GetNodeModelMatrix(int nodeIndex) const
{
    if (!m_Skeleton || nodeIndex < 0 || static_cast<std::size_t>(nodeIndex) >= m_Globals.size())
    {
        return Matrix::Identity;
    }
    return m_Globals[static_cast<std::size_t>(nodeIndex)] * m_Skeleton->RootInverse;
}

float Animator::GetNormalizedTime() const
{
    return m_Clock.GetNormalizedTime();
}

float Animator::GetBlendProgress() const
{
    if (IsBlending())
    {
        return std::clamp(m_BlendTime / m_BlendDuration, 0.0f, 1.0f);
    }
    return 1.0f;
}

float Animator::GetBlendWeight() const
{
    const float progress = GetBlendProgress();
    if (m_BlendCurve == BlendCurve::SmoothStep)
    {
        return progress * progress * (3.0f - 2.0f * progress);
    }
    return progress;
}

bool Animator::IsPlaybackFinished() const
{
    return m_Clock.Clip && !m_Clock.IsLooping && !IsBlending() && m_Clock.Time >= m_Clock.Clip->Duration;
}

void Animator::ModifyLocalPose(const std::function<void(const Skeleton&, std::vector<Matrix>&)>& modifier)
{
    if (!m_Skeleton || !modifier) return;

    modifier(*m_Skeleton, m_Locals);
    RebuildPoseMatrices();
}

void Animator::RebuildPoseMatrices()
{
    if (!m_Skeleton) return;

    for (std::size_t i = 0; i < m_Locals.size(); ++i)
    {
        const int parent = m_Skeleton->Nodes[i].ParentIndex;
        m_Globals[i] = (parent >= 0) ? m_Locals[i] * m_Globals[parent] : m_Locals[i];
    }
    std::fill(m_BoneMatrices.begin(), m_BoneMatrices.end(), Matrix::Identity);
    for (std::size_t i = 0; i < m_Skeleton->Bones.size(); ++i)
    {
        const SkeletonBone& bone = m_Skeleton->Bones[i];
        // V1 と同じ積順。V2 の HLSL は row_major なので GPU 用の転置は不要。
        m_BoneMatrices[i] = bone.Offset * m_Globals[bone.NodeIndex] * m_Skeleton->RootInverse;
    }
}
