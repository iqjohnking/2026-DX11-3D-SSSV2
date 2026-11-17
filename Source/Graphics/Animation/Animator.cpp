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
    m_Clip.reset();
    m_SourceClip.reset();
    m_SourceLocals.clear();
    m_SourceModelPose.clear();
    m_BlendTime = m_BlendDuration = 0.0f;
    m_Time = 0.0;
    m_HoldNormalizedTime = 1.0f;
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

void Animator::Play(
    std::shared_ptr<const AnimationClip> clip,
    bool isLooping,
    float speed,
    float startNormalizedTime,
    std::span<const AnimationEventMarker> events)
{
    m_Clip = std::move(clip);
    m_SourceClip.reset();
    m_SourceLocals.clear();
    m_SourceModelPose.clear();
    m_BlendTime = m_BlendDuration = 0.0f;
    m_Time = 0.0;
    m_HoldNormalizedTime = 1.0f;
    m_IsLooping = isLooping;
    m_Speed = std::isfinite(speed) ? std::max(speed, 0.0f) : 0.0f;
    if (m_Clip && std::isfinite(startNormalizedTime))
    {
        m_Time = m_Clip->Duration * std::clamp(startNormalizedTime, 0.0f, 1.0f);
    }
    BeginEventPlayback(events);
    Update(0.0f);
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

    if (!m_Clip || !clip || !std::isfinite(blendSeconds) || blendSeconds <= 0.0f)
    {
        Play(std::move(clip), isLooping, speed, targetStartNormalizedTime, events);
        return;
    }
    // 混合を割り込む場合は、現在見えている姿勢を始点として保持する。
    const bool isSourceHeld = !m_IsLooping && m_HoldNormalizedTime < 1.0f &&
        m_Time >= m_Clip->Duration * m_HoldNormalizedTime;
    m_SourceClip = (IsBlending() || isSourcePoseFrozen || isSourceHeld) ? nullptr : m_Clip;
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
    m_SourceTime = m_Time;
    m_SourceSpeed = m_Speed;
    m_IsSourceLooping = m_IsLooping;
    m_Clip = std::move(clip);
    m_Time = 0.0;
    m_HoldNormalizedTime = 1.0f;
    m_Speed = std::isfinite(speed) ? std::max(speed, 0.0f) : 0.0f;
    m_IsLooping = isLooping;
    m_BlendTime = 0.0f;
    m_BlendDuration = blendSeconds;
    m_BlendCurve = curve;
    if (std::isfinite(targetStartNormalizedTime))
    {
        m_Time = m_Clip->Duration * std::clamp(targetStartNormalizedTime, 0.0f, 1.0f);
    }
    BeginEventPlayback(events);
    Update(0.0f);
}

void Animator::BeginEventPlayback(std::span<const AnimationEventMarker> events)
{
    ++m_PlaybackId;
    m_TriggeredEvents.clear();
    m_EventMarkers.assign(events.begin(), events.end());
    if (events.empty() && m_Clip && m_Clip->Duration > 0.0)
    {
        for (const AnimationEvent& event : m_Clip->Events)
        {
            m_EventMarkers.push_back({event.Time / m_Clip->Duration, event.Name, AnimationEventRepeat::EachLoop});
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

void Animator::CollectEvents(double advanceTicks)
{
    if (!m_Clip || m_Clip->Duration <= 0.0 || advanceTicks <= 0.0) return;

    double start = m_Time;
    double remaining = advanceTicks;
    bool isStartIncluded = m_IsStartEventsIncluded;
    do
    {
        const double end = std::min(start + remaining, m_Clip->Duration);
        for (std::size_t index = 0; index < m_EventMarkers.size(); ++index)
        {
            const AnimationEventMarker& marker = m_EventMarkers[index];
            if (m_EventFired[index] && marker.Repeat == AnimationEventRepeat::Once)
            {
                continue;
            }
            const double time = marker.ClipRatio * m_Clip->Duration;
            if ((time > start || (isStartIncluded && time == start)) && time <= end)
            {
                m_EventFired[index] = true;
                m_TriggeredEvents.push_back({m_PlaybackId, AnimationPlaybackEventKind::Marker, marker.Name});
            }
        }
        remaining -= end - start;
        if (!m_IsLooping || end < m_Clip->Duration)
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
                m_TriggeredEvents.push_back({m_PlaybackId, AnimationPlaybackEventKind::Marker, marker.Name});
            }
        }
    } while (remaining > 0.0);
    m_IsStartEventsIncluded = false;
}

void Animator::SetPlaybackSettings(bool isLooping, float speed)
{
    m_IsLooping = isLooping;
    m_Speed = std::isfinite(speed) ? std::max(speed, 0.0f) : 0.0f;
}

void Animator::SetHoldNormalizedTime(float normalizedTime)
{
    m_HoldNormalizedTime = std::isfinite(normalizedTime) ? std::clamp(normalizedTime, 0.0f, 1.0f) : 1.0f;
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
    if (m_Clip && m_Clip->Duration > 0.0)
    {
        return static_cast<float>(std::clamp(m_Time / m_Clip->Duration, 0.0, 1.0));
    }
    return 0.0f;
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
    return m_Clip && !m_IsLooping && !IsBlending() && m_Time >= m_Clip->Duration;
}

void Animator::Update(float deltaTime)
{
    m_PlaybackStep = {};
    m_TriggeredEvents.clear();
    if (!m_Skeleton) return;

    const float safeDeltaTime = std::isfinite(deltaTime) ? std::max(deltaTime, 0.0f) : 0.0f;
    if (m_Clip)
    {
        double advanceTicks = static_cast<double>(safeDeltaTime) * m_Clip->TicksPerSecond * m_Speed;
        if (m_Clip->Duration > 0.0)
        {
            m_PlaybackStep.StartClipRatio = m_Time / m_Clip->Duration;
            m_PlaybackStep.RequestedClipAdvance = advanceTicks / m_Clip->Duration;
            m_PlaybackStep.AdvanceClipRatio = m_IsLooping ? m_PlaybackStep.RequestedClipAdvance :
                std::min(m_PlaybackStep.RequestedClipAdvance, std::max(static_cast<double>(m_HoldNormalizedTime) - m_PlaybackStep.StartClipRatio, 0.0));
        }
        if (!m_IsLooping && m_HoldNormalizedTime < 1.0f)
        {
            // 目標とイベントだけを制限し、混合時間と混合元は止めない。
            const double remaining = std::max(m_Clip->Duration * m_HoldNormalizedTime - m_Time, 0.0);
            advanceTicks = std::min(advanceTicks, remaining);
            CollectEvents(advanceTicks);
            m_Time += advanceTicks;
        }
        else
        {
            CollectEvents(advanceTicks);
            AdvanceTime(m_Time, *m_Clip, safeDeltaTime, m_IsLooping, m_Speed);
        }
        m_Clip->SampleLocalMatrices(m_Time, m_FallbackLocals, m_Locals);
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
