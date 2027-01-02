#include "Object/Character/Lucian/Animation/LucianAnimationController.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include <Windows.h>

#include "Object/Character/Lucian/Action/LucianActionSettings.h"
#include "Object/Character/Lucian/Action/LucianActionTable.h"
#include "Object/Transform.h"

#include "Resource/ResourceManager.h"

// ===== 時間と姿勢の分担 =====

// Action時計（m_ActionClock）：正式Actionの素材の再生位置。Actionの判定（停止位置・前進・イベント）はここだけを読む。
// Animator（m_Animator）：表示する姿勢。先行表示では次の候補へ早めに混合するが、Action時計は変えない。
// 先行表示をしていない間は、両者は同じ素材を同じ位置で再生している。

// ===== Root Motion の流れ（RunTurn180・RunToStop）=====

// 1. Update：Action時計を進め、正式Actionの素材の Hips の前回からの水平移動と旋回を m_RootMotionDelta に入れる。
//    Hips は表示中の姿勢から量らず、読み込み時に取った表（RootCurve）をAction時計の位置で引く（混合・先行表示の影響を受けない）。
// 2. CorrectPose：姿勢の Hips を開始時の水平位置へ戻し、Actor へ渡した旋回も戻す。
//    こうしないと Actor が素材の分だけ動いた上に、姿勢もさらに同じだけ動いて二重に進む・回る。
// 3. Action（LucianAction_Locomotion / LucianAction_RunTurn）：差分を受け取り、開始時の向きでワールドの速度にして移動へ渡す。
//    旋回は Actor の向きへ足す。
// 素材を切り替えるたびに ResetRootMotion で差分の起点を取り直す（前の素材の Hips の位置と比べない）。

namespace
{
    // 素材の水平移動を Actor へ渡し、姿勢からは除く素材（旋回も渡すのは RunTurn180 だけ）。それ以外は素材の根の位置をそのまま表示する。
    bool IsRootMotionAnimation(LucianAnimationState state)
    {
        return state == LucianAnimationState::RunTurn180 || state == LucianAnimationState::RunToStop;
    }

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

    std::optional<State> FindAnimationStateByName(const std::string& name)
    {
        for (std::size_t index = 0; index < LucianAnimationController::kAnimationStateCount; ++index)
        {
            const State state = static_cast<State>(index);
            if (name == LucianAnimationController::GetAnimationStateName(state)) return state;
        }
        return std::nullopt;
    }

    bool IsValid(State state)
    {
        return static_cast<std::size_t>(state) < LucianAnimationController::kAnimationStateCount;
    }

    float GetYaw(const DirectX::SimpleMath::Matrix& matrix)
    {
        using DirectX::SimpleMath::Vector3;
        const Vector3 forward = Vector3::TransformNormal(Vector3::Forward, matrix);
        return std::atan2(-forward.x, -forward.z);
    }
}

// ===== 準備 =====

const LucianAnimationDefinition* LucianAnimationDefinitionSet::Find(LucianAnimationState animationState) const
{
    if (static_cast<std::size_t>(animationState) >= std::size(LucianActionTable::kAnimations)) return nullptr;

    return &(this->*LucianActionTable::GetAnimationEntry(animationState).Definition);
}

bool LucianAnimationDefinition::IsValid() const
{
    const LucianAnimationDefinition& definition = *this;
    return !definition.AnimationFile.empty() &&
        std::isfinite(definition.FootIKMinContactRange) && definition.FootIKMinContactRange >= 0.0f &&
        std::isfinite(definition.ModelYawOffsetDegrees);
}

bool LucianAnimationController::Initialize(
    const std::string& modelPath,
    const Skeleton& skeleton,
    const LucianAnimationDefinitionSet& animationDefinitions,
    const PlaybackTable& playbacks,
    const FootIK::Settings& footIK,
    std::string& error)
{
    error.clear();
    LucianAnimationController nextController;
    std::array<std::shared_ptr<const AnimationClip>, kAnimationStateCount> clips;
    std::array<std::shared_ptr<const AnimationClip>, kAnimationStateCount> mirrorClips;
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    for (std::size_t i = 0; i < kAnimationStateCount; ++i)
    {
        const LucianAnimationDefinition* definition = animationDefinitions.Find(static_cast<State>(i));
        if (!definition || !definition->IsValid())
        {
            error = "Lucian animation definition is invalid.";
            return false;
        }
        if (!playbacks[i].IsValid() || !definition->IsCompatible(playbacks[i]))
        {
            error = std::string("Lucian animation playback is invalid: ") + GetAnimationStateName(static_cast<State>(i));
            return false;
        }
        const std::string path = std::string(LucianAnimationDefinitionSet::kDirectory) + definition->AnimationFile;
        clips[i] = resources->LoadAnimationClip(modelPath, path, error);
        if (!clips[i])
        {
            error = std::string("Lucian animation ") + GetAnimationStateName(static_cast<State>(i)) + ": " + error;
            return false;
        }
        if (!definition->MirrorAnimationFile.empty())
        {
            mirrorClips[i] = resources->LoadAnimationClip(modelPath, std::string(LucianAnimationDefinitionSet::kDirectory) + definition->MirrorAnimationFile, error);
            if (!mirrorClips[i])
            {
                error = std::string("Lucian mirror animation ") + GetAnimationStateName(static_cast<State>(i)) + ": " + error;
                return false;
            }
        }
    }
    if (!nextController.m_Animator.Initialize(skeleton))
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
    if (!nextController.m_FootIK.Initialize(skeleton, MakeLucianFootIKRig(), footIK))
    {
        error = "Lucian skeleton is missing a valid Foot IK leg chain.";
        return false;
    }
    nextController.m_RootMotionNodeIndex = skeleton.FindNodeIndex("Hips");
    if (nextController.m_RootMotionNodeIndex < 0)
    {
        error = "Lucian skeleton is missing the Hips node required for RunTurn180.";
        return false;
    }
    // 止まる演出の出だしの速さを素材から量る。ダッシュからこの速さで受け渡し、素材の移動へつなぐ。
    {
        constexpr float kStartWindowSeconds = 0.1f;
        Animator sampler;
        if (sampler.Initialize(skeleton))
        {
            const int root = nextController.m_RootMotionNodeIndex;
            sampler.Play(clips[static_cast<std::size_t>(State::RunToStop)], false, 1.0f, 0.0f);
            sampler.Update(0.0f);
            const DirectX::SimpleMath::Vector3 start = sampler.GetNodeModelMatrix(root).Translation();
            sampler.Update(kStartWindowSeconds);
            DirectX::SimpleMath::Vector3 moved = sampler.GetNodeModelMatrix(root).Translation() - start;
            moved.y = 0.0f;
            nextController.m_RunToStopStartSpeed = moved.Length() / kStartWindowSeconds;
        }
    }
    // Root Motion の素材（鏡像版を含む）の Hips を、素材の 1 秒あたり 120 点で取っておく。
    for (std::size_t i = 0; i < kAnimationStateCount; ++i)
    {
        if (!IsRootMotionAnimation(static_cast<State>(i))) continue;

        for (const std::shared_ptr<const AnimationClip>& clip : {clips[i], mirrorClips[i]})
        {
            Animator sampler;
            if (!clip || clip->Duration <= 0.0 || clip->TicksPerSecond <= 0.0 || !sampler.Initialize(skeleton)) continue;

            constexpr double kSamplesPerSecond = 120.0;
            const std::size_t count = static_cast<std::size_t>(std::ceil(clip->Duration / clip->TicksPerSecond * kSamplesPerSecond)) + 1;
            RootCurve curve;
            curve.Clip = clip.get();
            for (std::size_t sample = 0; sample < count; ++sample)
            {
                sampler.Play(clip, false, 1.0f, static_cast<float>(sample) / static_cast<float>(count - 1));
                const DirectX::SimpleMath::Matrix root = sampler.GetNodeModelMatrix(nextController.m_RootMotionNodeIndex);
                curve.Positions.push_back(root.Translation());
                curve.Yaws.push_back(GetYaw(root));
            }
            nextController.m_RootCurves.push_back(std::move(curve));
        }
    }
    // 鏡像版のある素材は、元の素材の開始時（Actionの再生開始位置）にどちらの足を前へ振り出しているかを量っておく。
    nextController.m_LeftFootNodeIndex = skeleton.FindNodeIndex("Foot.L");
    nextController.m_RightFootNodeIndex = skeleton.FindNodeIndex("Foot.R");
    for (std::size_t i = 0; i < kAnimationStateCount; ++i)
    {
        if (!mirrorClips[i]) continue;

        Animator sampler;
        if (nextController.m_LeftFootNodeIndex < 0 || nextController.m_RightFootNodeIndex < 0 || !sampler.Initialize(skeleton))
        {
            error = std::string("Lucian mirror animation needs Foot.L and Foot.R: ") + GetAnimationStateName(static_cast<State>(i));
            return false;
        }
        // 開始直後の短い間で、前（-Z）へ多く動いた足が振り出している足（腰の移動は両足に同じだけ乗るため差には影響しない）。
        constexpr float kSwingSampleSeconds = 0.05f;
        sampler.Play(clips[i], false, 1.0f, playbacks[i].StartClipRatio);
        sampler.Update(0.0f);
        const float leftStart = sampler.GetNodeModelMatrix(nextController.m_LeftFootNodeIndex).Translation().z;
        const float rightStart = sampler.GetNodeModelMatrix(nextController.m_RightFootNodeIndex).Translation().z;
        sampler.Update(kSwingSampleSeconds);
        const float leftMove = sampler.GetNodeModelMatrix(nextController.m_LeftFootNodeIndex).Translation().z - leftStart;
        const float rightMove = sampler.GetNodeModelMatrix(nextController.m_RightFootNodeIndex).Translation().z - rightStart;
        nextController.m_IsLeftFootSwingingAtStart[i] = leftMove < rightMove;
    }
    nextController.m_Clips = std::move(clips);
    nextController.m_MirrorClips = std::move(mirrorClips);
    nextController.m_AnimationDefinitions = &animationDefinitions;
    nextController.m_Playbacks = &playbacks;
#if defined(_DEBUG)
    nextController.m_IsPreviewing = false;
#endif
    // 遷移の既定値は必要な素材データ。読めない場合はキャラクターを作らない。
    if (!nextController.m_Transitions.Load(LucianAnimationTransitions::kDefaultPath, error))
    {
        error = "Lucian animation transitions: " + error;
        return false;
    }
    if (!nextController.PlayAnimationImmediately(State::Idle)) return false;

    *this = std::move(nextController);
    return true;
}

void LucianAnimationController::ApplyPlaybackToAnimators()
{
    if (!m_AnimationDefinitions) return;

    // 勝利演出の再生中は、ループせず演出の速度で最後まで再生する。
    const bool isVictoryPlaying = m_PlayingVictorySpeed.has_value();
    const bool isLooping = isVictoryPlaying ? false : IsLooping(m_AnimationState);
    const float speed = isVictoryPlaying ? m_PlayingVictorySpeed.value() : GetPlaybackSpeed(m_AnimationState);
    const LucianPlaybackSettings* playback = FindAppliedPlayback(m_AnimationState);
    const float holdNormalizedTime = isVictoryPlaying ? 1.0f : (playback ? playback->StopClipRatio : 1.0f);
    m_ActionClock.SetPlaybackSettings(isLooping, speed);
    m_ActionClock.SetHoldNormalizedTime(holdNormalizedTime);
    if (!m_IsEarlyDisplay)
    {
        m_Animator.SetPlaybackSettings(isLooping, speed);
        m_Animator.SetHoldNormalizedTime(holdNormalizedTime);
        return;
    }
    // 先行表示中の Animator は、表示している素材の再生方法に従う。
    m_Animator.SetPlaybackSettings(IsLooping(m_DisplayAnimationState), GetPlaybackSpeed(m_DisplayAnimationState));
    const LucianPlaybackSettings* displayPlayback = FindAppliedPlayback(m_DisplayAnimationState);
    m_Animator.SetHoldNormalizedTime(displayPlayback ? displayPlayback->StopClipRatio : 1.0f);
}

// クリップを読んだ後にしか分からない長さを検証する。Phase時計と同じ計算を使う。
bool LucianAnimationController::ValidateActionEvents(const LucianActionSettingsSet& actionSettingsSet, std::string& error) const
{
    for (const LucianActionTable::ActionSettingsEntry& entry : LucianActionTable::kActionSettings)
    {
        const LucianActionSettings& actionSettings = actionSettingsSet.*entry.Settings;
        for (std::size_t phaseIndex = 0; phaseIndex < actionSettings.Phases.size(); ++phaseIndex)
        {
            const LucianActionPhaseSettings& phase = actionSettings.Phases[phaseIndex];
            const std::shared_ptr<const AnimationClip> clip = GetClip(phase.Animation);
            if (!clip || clip->Duration <= 0.0 || clip->TicksPerSecond <= 0.0)
            {
                error = std::string("actions.") + entry.Name + ".phases[" + std::to_string(phaseIndex) +
                    "].animation: animation clip must have a positive duration.";
                return false;
            }
            const float fullSeconds = static_cast<float>(clip->Duration / clip->TicksPerSecond);
            const float duration = phase.GetDurationSeconds(fullSeconds);
            const bool isTimed = phase.End == LucianPhaseEnd::Animation || phase.End == LucianPhaseEnd::Time;
            const bool isContinuedClip = phaseIndex > 0 && actionSettings.Phases[phaseIndex - 1].Animation == phase.Animation;
            for (std::size_t index = 0; index < actionSettings.Events.size(); ++index)
            {
                const LucianActionEventDefinition& event = actionSettings.Events[index];
                if (event.Phase && *event.Phase != phase.Phase)
                {
                    continue;
                }
                bool isUnreachable = isTimed && event.TimeBasis == LucianEventTime::PhaseSeconds && event.Time > duration + 1.0e-6f;
                if (isTimed && !isContinuedClip && event.TimeBasis == LucianEventTime::ClipRatio)
                {
                    const float seconds = (event.Time - phase.Playback.StartClipRatio) * fullSeconds / phase.Playback.PlaybackSpeed;
                    isUnreachable = seconds > duration + 1.0e-6f;
                }
                if (isUnreachable)
                {
                    const char* key = (event.TimeBasis == LucianEventTime::PhaseSeconds) ? "atPhaseSeconds" : "atClipRatio";
                    error = std::string("actions.") + entry.Name + ".events[" + std::to_string(index) + "]." + key +
                        " exceeds the phase duration (animation " + GetAnimationStateName(phase.Animation) + ").";
                    return false;
                }
            }
        }
    }
    return true;
}

// ===== 開始 =====

bool LucianAnimationController::PlayAnimationImmediately(State state)
{
    const LucianPlaybackSettings* playback = FindAppliedPlayback(state);
    if (!playback || !HasAnimationClip(state)) return false;

    return PlayAnimationImmediately(state, playback->StartClipRatio);
}

bool LucianAnimationController::PlayAnimationImmediately(State state, float startClipRatio)
{
    m_PlayingVictorySpeed.reset();
    const LucianPlaybackSettings* playback = FindAppliedPlayback(state);
    if (!m_AnimationDefinitions || !playback || !HasAnimationClip(state)) return false;

    CancelPreviewTransition();
    ClearEarlyDisplay();
    m_Animator.Play(GetClip(state), IsLooping(state), GetPlaybackSpeed(state), startClipRatio);
    m_ActionClock.Play(GetClip(state), IsLooping(state), GetPlaybackSpeed(state), startClipRatio);
    m_AnimationState = state;
    m_DisplayAnimationState = state;
    ApplyPlaybackToAnimators();
    ResetRootMotion();
    return true;
}

bool LucianAnimationController::TransitionTo(State state)
{
    return RequestTransition(state, GetTransitionSettings(m_AnimationState, state));
}

bool LucianAnimationController::TransitionTo(State state, const AnimationTransitionSettings& settings)
{
    return RequestTransition(state, settings);
}

bool LucianAnimationController::RestartTransition(State state, const AnimationTransitionSettings& settings)
{
    if (state != m_AnimationState)
    {
        return TransitionTo(state, settings);
    }
    if (!HasAnimationClip(state) || !LucianAnimationTransitions::IsValid(settings)) return false;

    return BeginTransition(state, settings);
}

bool LucianAnimationController::PlayVictory(const std::string& name, float blendSeconds, float speed)
{
    const std::optional<State> state = FindAnimationStateByName(name);
    if (!state || !HasAnimationClip(*state) || !std::isfinite(blendSeconds) || blendSeconds < 0.0f || !std::isfinite(speed) || speed <= 0.0f) return false;

    ClearEarlyDisplay();
    CancelPreviewTransition();
    ResetRootMotion();
    m_AnimationState = *state;
    m_DisplayAnimationState = *state;
#if defined(_DEBUG)
    m_IsPreviewing = false;
#endif
    m_PlayingVictorySpeed = speed;
    // 通常Actionのループ設定は変えず、演出中の一回だけ最後まで再生する。
    m_Animator.BlendTo(GetClip(*state), blendSeconds, true, Animator::BlendCurve::SmoothStep, false, speed, 0.0f);
    m_Animator.SetHoldNormalizedTime(1.0f);
    m_ActionClock.Play(GetClip(*state), false, speed, 0.0f);
    return true;
}

#if defined(_DEBUG)
bool LucianAnimationController::StartPreview(State fromAnimation)
{
    if (!PlayAnimationImmediately(fromAnimation)) return false;

    m_IsPreviewing = true;
    return true;
}

void LucianAnimationController::StopPreview(State returnAnimation)
{
    m_IsPreviewing = false;
    PlayAnimationImmediately(returnAnimation);
}

void LucianAnimationController::SeekPreview(float clipRatio)
{
    if (!m_IsPreviewing || !std::isfinite(clipRatio)) return;

    const LucianPlaybackSettings* playback = FindAppliedPlayback(m_AnimationState);
    if (!playback) return;

    CancelPreviewTransition();
    ClearEarlyDisplay();
    m_Animator.Play(GetClip(m_AnimationState), IsLooping(m_AnimationState), GetPlaybackSpeed(m_AnimationState), clipRatio);
    m_ActionClock.Play(GetClip(m_AnimationState), IsLooping(m_AnimationState), GetPlaybackSpeed(m_AnimationState), clipRatio);
    m_DisplayAnimationState = m_AnimationState;
    ResetRootMotion();
    Update(0.0f);
}

#endif

// ===== 毎フレーム =====

void LucianAnimationController::Update(float deltaTime)
{
    if (!m_AnimationDefinitions) return;
#if defined(_DEBUG)
    if (IsPreviewing())
    {
        TryStartPreviewTransition();
    }
#endif
    const LucianAnimationDefinition* definition = m_AnimationDefinitions->Find(m_AnimationState);
    const LucianPlaybackSettings* playback = FindAppliedPlayback(m_AnimationState);
    if (!definition || !playback) return;

    ApplyPlaybackToAnimators();
    using namespace DirectX::SimpleMath;
    const bool isVictoryPlaying = m_PlayingVictorySpeed.has_value();
    // Hips は表示中の姿勢ではなく、正式Actionの素材の表（RootCurve）をAction時計の位置で引く。
    // 表示の混合や先行表示が Actor の移動に混ざらない。表が無い素材は移動を渡さない（読み込み時に全素材分作るので通常は起きない）。
    const RootCurve* rootCurve = FindRootCurve(m_ActionClock.Clip.get());
    const bool isRootMotionUsed = !isVictoryPlaying && IsRootMotionAnimation(m_AnimationState) && m_RootMotionNodeIndex >= 0 && rootCurve;
    // 特例（RunToStop だけ）：Root Motion を姿勢より m_RootMotionDelaySeconds 遅らせる。
    // 引く位置は停止位置で止まる Action時計ではなく、止まらずに数えた位置（m_RootMotionClipRatio）から遅らせる。
    // こうすると姿勢が停止位置で止まった後も、遅れた分だけ移動が進み、停止位置に追い付いて止まる。
    const LucianPlaybackSettings* rootPlayback = FindAppliedPlayback(m_AnimationState);
    const float fullClipSeconds = GetFullClipSeconds(m_AnimationState);
    const float rootDelayRatio = (fullClipSeconds > 0.0f) ? m_RootMotionDelaySeconds / fullClipSeconds : 0.0f;
    const auto sampleRoot = [&](Vector3& position, float& yaw)
    {
        const float startRatio = rootPlayback ? rootPlayback->StartClipRatio : 0.0f;
        const float stopRatio = rootPlayback ? rootPlayback->StopClipRatio : 1.0f;
        rootCurve->Sample(std::clamp(m_RootMotionClipRatio - rootDelayRatio, startRatio, stopRatio), position, yaw);
    };
    // 素材の最初の Update では、進める前の（開始位置の）Hips を固定位置と前回値にする。
    // 進めた後で取ると、最初のフレームの移動が差分から抜け落ちる。
    if (isRootMotionUsed && !m_IsRootMotionInitialized)
    {
        m_RootMotionClipRatio = m_ActionClock.GetNormalizedTime();
        sampleRoot(m_PreviousRootPosition, m_PreviousRootYaw);
        m_RootMotionAnchor = m_PreviousRootPosition;
        m_IsRootMotionInitialized = true;
    }
    m_ActionClock.Advance(deltaTime);
    // 停止位置で止めない進み（RequestedClipAdvance）を足す。遅れが無ければ、停止位置までは Action時計と同じ位置。
    m_RootMotionClipRatio += static_cast<float>(m_ActionClock.Step.RequestedClipAdvance);
    m_Animator.Update(deltaTime);
#if defined(_DEBUG)
    // 先行表示をしていない間は、Action時計と Animator は同じ位置のはず。計算は同じ型なので、ずれたら再生や設定の渡し漏れ。
    if (!m_IsEarlyDisplay && m_ActionClock.Clip)
    {
        const double clockRatio = m_ActionClock.Step.StartClipRatio;
        const double animatorRatio = m_Animator.GetPlaybackStep().StartClipRatio;
        const bool isMismatched = std::abs(m_ActionClock.GetNormalizedTime() - m_Animator.GetNormalizedTime()) > 1.0e-4f ||
            std::abs(clockRatio - animatorRatio) > 1.0e-4 ||
            std::abs(m_ActionClock.Step.AdvanceClipRatio - m_Animator.GetPlaybackStep().AdvanceClipRatio) > 1.0e-6;
        if (isMismatched && !m_IsClockMismatchReported)
        {
            m_IsClockMismatchReported = true;
            OutputDebugStringA((std::string("[LucianAnimation] Action clock differs from Animator: ") + GetAnimationStateName(m_AnimationState) +
                " clock=" + std::to_string(m_ActionClock.GetNormalizedTime()) + " animator=" + std::to_string(m_Animator.GetNormalizedTime()) + "\n").c_str());
        }
    }
#endif
    // 差分は正式Actionの素材の Hips から取る。先行表示した次の候補の素材は見た目だけで、Actor を動かさない。
    m_RootMotionDelta = {};
    if (isRootMotionUsed)
    {
        Vector3 position;
        float yaw = 0.0f;
        sampleRoot(position, yaw);
        m_RootMotionDelta.Translation = position - m_PreviousRootPosition;
        m_RootMotionDelta.Translation.y = 0.0f;
        // 旋回を Actor へ渡すのは走行転向だけ。止まる演出の腰のひねりは姿勢に残し、終わった後の向きを変えない。
        if (m_AnimationState == State::RunTurn180)
        {
            m_RootMotionDelta.Yaw = std::remainder(yaw - m_PreviousRootYaw, DirectX::XM_2PI);
        }
        m_PreviousRootPosition = position;
        m_PreviousRootYaw = yaw;
        m_RootYaw += m_RootMotionDelta.Yaw;
    }
    CorrectPose(GetDisplayAnimationState());
    // 先行表示を取り消して正式Actionの位置へ戻す混合が終わったら、Animator は再びAction時計と同じ位置を再生している。
    if (m_IsEarlyDisplay && m_IsDisplayAlignedToAction && m_DisplayAnimationState == m_AnimationState && !m_Animator.IsBlending())
    {
        ClearEarlyDisplay();
    }
    // 表示姿勢の足の前後位置を残す。鏡像版を選ぶとき、どちらの足を振り出しているかをこの差で見る（SelectClipBySwingFoot）。
    if (m_LeftFootNodeIndex >= 0 && m_RightFootNodeIndex >= 0)
    {
        m_PreviousLeftFootZ = m_LeftFootZ;
        m_PreviousRightFootZ = m_RightFootZ;
        m_LeftFootZ = m_Animator.GetNodeModelMatrix(m_LeftFootNodeIndex).Translation().z;
        m_RightFootZ = m_Animator.GetNodeModelMatrix(m_RightFootNodeIndex).Translation().z;
    }
}

void LucianAnimationController::ApplyFootIK(
    bool isGrounded,
    const Transform& transform,
    const StageCollisionData& stageCollision,
    float deltaTime)
{
    // IK が無効なフレームでは前回の描画情報と腰の下げ量を残さない。
    m_FootIKDebugLegs = {};
    const State displayState = GetDisplayAnimationState();
    const LucianAnimationDefinition* definition =
        (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(displayState) : nullptr;
    if (!isGrounded || !m_FootIK.IsInitialized() || !definition || !definition->IsFootIKEnabled)
    {
        m_FootIK.ResetPelvisDrop();
        return;
    }

    const Matrix actorWorld = transform.GetMatrix();
    const LucianAnimationDefinition& displayDefinition = *definition;
    m_Animator.ModifyLocalPose([&](
        const Skeleton& skeleton,
        std::vector<DirectX::SimpleMath::Matrix>& localPose)
    {
        m_FootIK.Apply(
            skeleton,
            localPose,
            actorWorld,
            stageCollision,
            deltaTime,
            displayDefinition.FootIKMinContactRange,
            &m_FootIKDebugLegs);
    });
}

LucianAnimationController::RootMotionDelta LucianAnimationController::ConsumeRootMotionDelta()
{
    return std::exchange(m_RootMotionDelta, RootMotionDelta{});
}

void LucianAnimationController::PrepareEarlyTransition(std::optional<State> nextAnimation, std::optional<float> targetStartClipRatio,
    std::optional<float> secondsUntilPhaseEnd)
{
    if (!nextAnimation || *nextAnimation == m_AnimationState || !HasAnimationClip(*nextAnimation))
    {
        CancelEarlyTransition();
        return;
    }
    AnimationTransitionSettings settings = GetTransitionSettings(m_AnimationState, *nextAnimation);
    if (targetStartClipRatio)
    {
        settings.TargetStartClipRatio = *targetStartClipRatio;
    }
    // Phase の残りが EarlySeconds 以下になったら先行表示を始める。
    const bool isEarlyStartReached = settings.StartMode == AnimationTransitionStartMode::BeforeEnd &&
        secondsUntilPhaseEnd && *secondsUntilPhaseEnd <= settings.EarlySeconds;
    if (!isEarlyStartReached)
    {
        CancelEarlyTransition();
        return;
    }
    if (m_IsEarlyDisplay && m_DisplayAnimationState == *nextAnimation) return;

    const State sourceAnimation = GetDisplayAnimationState();
    const LucianAnimationDefinition* definition = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(sourceAnimation) : nullptr;
    if (!definition)
    {
        CancelEarlyTransition();
        return;
    }
    // ここから Animator は次の候補を表示する。正式Actionの時間はAction時計がそのまま数え続ける。
    m_IsEarlyDisplay = true;
    // 前方ダッシュ → RunToStop の先行表示：この間 Actor はまだダッシュの速度（RunToStop の出だしの速さまで減速）で進む。
    // 表示の RunToStop の腰は今の位置に固定し、素材の前進は Actor の移動に任せる（腰が前へ出たり後ろへ戻ったりしない）。
    m_EarlyStopRootAnchor.reset();
    if (m_AnimationState == State::DashForward && *nextAnimation == State::RunToStop && m_RootMotionNodeIndex >= 0)
    {
        m_EarlyStopRootAnchor = m_Animator.GetNodeModelMatrix(m_RootMotionNodeIndex).Translation();
    }
    const bool isSourcePoseFrozen = IsRootMotionAnimation(sourceAnimation) || definition->ModelYawOffsetDegrees != 0.0f;
    const bool isSourcePosePreserved = isSourcePoseFrozen || settings.IsCurrentPosePreserved;
    m_Animator.BlendTo(
        GetClip(*nextAnimation),
        settings.BlendSeconds,
        isSourcePosePreserved,
        settings.Curve, // 混合設定。
        IsLooping(*nextAnimation),
        GetPlaybackSpeed(*nextAnimation),              // 目標の再生設定。
        settings.TargetStartClipRatio);
    m_TransitionSource = sourceAnimation;
    m_DisplayAnimationState = *nextAnimation;
    m_IsDisplayAlignedToAction = false;
    ApplyPlaybackToAnimators();
}

// ===== 終了 =====

void LucianAnimationController::CancelEarlyTransition()
{
    if (!m_IsEarlyDisplay || m_DisplayAnimationState == m_AnimationState) return;

    const AnimationTransitionSettings settings = GetTransitionSettings(m_AnimationState, m_DisplayAnimationState);
    m_TransitionSource = m_DisplayAnimationState;
    // 現在の表示姿勢から、正式Actionの再生位置（Action時計）へ戻す。
    constexpr bool kIsSourcePoseFrozen = true;
    m_Animator.BlendTo(
        GetClip(m_AnimationState),
        settings.BlendSeconds,
        kIsSourcePoseFrozen,
        settings.Curve,
        IsLooping(m_AnimationState),
        GetPlaybackSpeed(m_AnimationState),
        GetClipRatio());
    m_DisplayAnimationState = m_AnimationState;
    m_IsDisplayAlignedToAction = true;
    m_EarlyStopRootAnchor.reset();
    ApplyPlaybackToAnimators();
}

void LucianAnimationController::FinishVictory()
{
    if (!m_PlayingVictorySpeed.has_value()) return;

    // 合成の途中でも、最後の姿勢だけを表示する。
    const float speed = m_PlayingVictorySpeed.value();
    m_Animator.Play(GetClip(m_AnimationState), false, speed, 1.0f);
    m_Animator.SetHoldNormalizedTime(1.0f);
    m_ActionClock.Play(GetClip(m_AnimationState), false, speed, 1.0f);
}

// ===== 細部 =====

// ----- 切り替えの手順（TransitionTo・RestartTransition から） -----

AnimationTransitionSettings LucianAnimationController::GetTransitionSettings(State fromAnimation, State toAnimation) const
{
    if (const std::optional<AnimationTransitionSettings> settings = m_Transitions.Find(fromAnimation, toAnimation))
    {
        return *settings;
    }
    // 個別の遷移設定がなければ遷移の既定値を使い、開始位置だけはActionの再生方法に従う。
    AnimationTransitionSettings settings = m_Transitions.GetDefaults();
    if (const LucianPlaybackSettings* playback = FindAppliedPlayback(toAnimation))
    {
        settings.TargetStartClipRatio = playback->StartClipRatio;
    }
    return settings;
}

// 正式な遷移は待たずに始める。開始の時機はAction側が決める。
bool LucianAnimationController::RequestTransition(State state, const AnimationTransitionSettings& settings)
{
    if (!HasAnimationClip(state) || !LucianAnimationTransitions::IsValid(settings)) return false;

    if (state == m_AnimationState)
    {
        CancelPreviewTransition();
        return true;
    }
#if defined(_DEBUG)
    // プレビューだけは先行表示の始点まで待ち、実ゲームで先行表示が始まる位置を確認できるようにする。
    // shortcut: 残りは再生範囲（停止位置まで）から数え、Phase の DurationSeconds 上限は見ない。上限で切る Phase をプレビューで正確に見たくなったら Phase を渡す。
    const LucianPlaybackSettings* playback = FindAppliedPlayback(m_AnimationState);
    if (IsPreviewing() && settings.StartMode == AnimationTransitionStartMode::BeforeEnd && playback && !IsLooping(m_AnimationState) &&
        (playback->StopClipRatio - GetClipRatio()) * GetFullClipSeconds(m_AnimationState) > settings.EarlySeconds)
    {
        m_PreviewPending = PreviewTransition{m_AnimationState, state};
        return false;
    }
#endif
    return BeginTransition(state, settings);
}

bool LucianAnimationController::BeginTransition(State state, const AnimationTransitionSettings& settings)
{
    if (!m_AnimationDefinitions) return false;

    m_PlayingVictorySpeed.reset();
    const State source = GetDisplayAnimationState();
    const LucianAnimationDefinition* sourceDefinition = m_AnimationDefinitions->Find(source);
    const LucianPlaybackSettings* targetPlayback = FindAppliedPlayback(state);
    if (!sourceDefinition || !targetPlayback) return false;

    CancelPreviewTransition();
    // 先行表示と違う素材へ移るときだけ固定位置を捨てる。先行表示した RunToStop へ正式に移るときは残し、表示の腰を飛ばさない。
    if (m_DisplayAnimationState != state)
    {
        m_EarlyStopRootAnchor.reset();
    }
    // 先行表示した目標へ正式に移る際は、表示を巻き戻さず、動作の時計も表示中の位置から始める。
    // それ以外（先行表示なし・別の素材・同じ状態の再開）は、表示中の姿勢から目標へ混合する。
    const bool isEarlyTargetReached = m_IsEarlyDisplay && m_DisplayAnimationState == state && m_AnimationState != state;
    if (!isEarlyTargetReached)
    {
        // 補正済みの姿勢を混合元に固定し、元クリップの Root Motion を再サンプリングしない。
        const bool isSourcePoseFrozen = IsRootMotionAnimation(source) || sourceDefinition->ModelYawOffsetDegrees != 0.0f;
        const bool isSourcePosePreserved = isSourcePoseFrozen || settings.IsCurrentPosePreserved;
        m_Animator.BlendTo(
            GetClip(state),
            settings.BlendSeconds,
            isSourcePosePreserved,
            settings.Curve,
            IsLooping(state),
            GetPlaybackSpeed(state),
            settings.TargetStartClipRatio);
        m_TransitionSource = source;
        m_DisplayAnimationState = state;
        // 先行表示中だった場合は、表示が目標の先頭から再生し直すので、混合が終われば先行表示をやめられる。
        m_IsDisplayAlignedToAction = true;
    }
    // 先行表示した目標へ移るときは、Action時計を表示の位置から始めて表示とそろえる。
    // 目標の先頭から数えると、表示だけが先に停止位置へ着いて止まり、Action の終わりまで余計に待つ。
    const float clockStartClipRatio = isEarlyTargetReached ? m_Animator.GetNormalizedTime() : settings.TargetStartClipRatio;
    m_ActionClock.Play(GetClip(state), IsLooping(state), GetPlaybackSpeed(state), clockStartClipRatio);
    m_AnimationState = state;
    ApplyPlaybackToAnimators();
    ResetRootMotion();
    return true;
}

void LucianAnimationController::SelectClipBySwingFoot(State state)
{
    const std::size_t index = static_cast<std::size_t>(state);
    if (!IsValid(state) || !m_MirrorClips[index] || m_LeftFootNodeIndex < 0 || m_RightFootNodeIndex < 0) return;

    // 直前の Update で前（-Z）へ多く動いた足が、今振り出している足。着地している足は後ろへ動いている。
    const bool isLeftFootSwinging = (m_LeftFootZ - m_PreviousLeftFootZ) < (m_RightFootZ - m_PreviousRightFootZ);
    m_IsMirrorSelected[index] = isLeftFootSwinging != m_IsLeftFootSwingingAtStart[index];
}

#if defined(_DEBUG)
bool LucianAnimationController::TryStartPreviewTransition()
{
    if (!m_PreviewPending) return false;

    if (m_PreviewPending->From != m_AnimationState || !HasAnimationClip(m_PreviewPending->To))
    {
        CancelPreviewTransition();
        return false;
    }
    return TransitionTo(m_PreviewPending->To);
}
#endif

// ----- 混合元の姿勢の置き直し -----

void LucianAnimationController::RebaseBlendSource(const DirectX::SimpleMath::Matrix& modelTransform)
{
    m_Animator.RebaseBlendSource(modelTransform);
}

void LucianAnimationController::RebaseEarlyBlendSource(const DirectX::SimpleMath::Matrix& modelTransform)
{
    if (m_IsEarlyDisplay)
    {
        m_Animator.RebaseBlendSource(modelTransform);
    }
}

// ----- Root Motion と姿勢の補正 -----

void LucianAnimationController::RootCurve::Sample(float normalizedTime, DirectX::SimpleMath::Vector3& position, float& yaw) const
{
    if (Positions.empty())
    {
        position = DirectX::SimpleMath::Vector3::Zero;
        yaw = 0.0f;
        return;
    }
    const float scaled = std::clamp(normalizedTime, 0.0f, 1.0f) * static_cast<float>(Positions.size() - 1);
    const std::size_t index = std::min(static_cast<std::size_t>(scaled), Positions.size() - 1);
    const std::size_t next = std::min(index + 1, Positions.size() - 1);
    const float t = scaled - static_cast<float>(index);
    position = DirectX::SimpleMath::Vector3::Lerp(Positions[index], Positions[next], t);
    yaw = Yaws[index] + std::remainder(Yaws[next] - Yaws[index], DirectX::XM_2PI) * t;
}

const LucianAnimationController::RootCurve* LucianAnimationController::FindRootCurve(const AnimationClip* clip) const
{
    for (const RootCurve& curve : m_RootCurves)
    {
        if (curve.Clip == clip) return &curve;
    }
    return nullptr;
}

std::optional<DirectX::SimpleMath::Vector3> LucianAnimationController::FindHipsAnchor(State state) const
{
    if (!IsRootMotionAnimation(state)) return std::nullopt;

    // 前方ダッシュから先行表示した RunToStop は、先行表示を始めたときの腰の位置に固定する。
    // 正式な RunToStop が始まってもこの表示を使い続けるため、こちらを優先する。
    const bool isEarlyStopDisplay = m_IsEarlyDisplay && state == State::RunToStop;
    if (isEarlyStopDisplay && m_EarlyStopRootAnchor)
    {
        return m_EarlyStopRootAnchor;
    }
    // それ以外は、正式な素材の開始時の腰の位置。最初の Update までは未確定なので固定しない。
    if (m_IsRootMotionInitialized)
    {
        return m_RootMotionAnchor;
    }
    return std::nullopt;
}

void LucianAnimationController::CorrectPose(State state)
{
    using namespace DirectX::SimpleMath;
    const LucianAnimationDefinition* definition = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(state) : nullptr;
    if (!definition) return;

    Animator& animator = m_Animator;
    if (const std::optional<Vector3> anchor = FindHipsAnchor(state))
    {
        const Matrix root = animator.GetNodeModelMatrix(m_RootMotionNodeIndex);
        const Vector3 position = root.Translation();
        // Actor に渡した旋回（m_RootYaw）を Hips から戻し、水平位置を固定位置へ戻す。高さは素材のまま（しゃがみ・上下動を残す）。
        Matrix correctedRoot = root * Matrix::CreateRotationY(-m_RootYaw);
        correctedRoot.Translation({anchor->x, position.y, anchor->z});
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
            {
                if (skeleton.Nodes[i].ParentIndex < 0)
                {
                    pose[i] *= localCorrection;
                }
            }
        });
    }
}

void LucianAnimationController::ResetRootMotion()
{
    m_IsRootMotionInitialized = false;
    m_RootYaw = 0.0f;
    m_RootMotionDelta = {};
    // 遅らせるのは RunToStop だけ。素材を切り替えるたびに戻し、RunToStop の開始時に Action 側が入れ直す。
    m_RootMotionDelaySeconds = 0.0f;
#if defined(_DEBUG)
    m_IsClockMismatchReported = false;
#endif
}

// ----- 素材と再生の問い合わせ -----

bool LucianAnimationController::IsAtStopClipRatio() const
{
    const LucianPlaybackSettings* playback = FindAppliedPlayback(m_AnimationState);
    // 停止位置への接近は float と double の換算を挟むため、わずかな手前で止まっても到達とみなす。
    return playback && GetClipRatio() + 1.0e-5f >= playback->StopClipRatio;
}

bool LucianAnimationController::HasAnimationClip(State state) const
{
    return GetClip(state) != nullptr;
}

std::shared_ptr<const AnimationClip> LucianAnimationController::GetClip(State state) const
{
    if (IsValid(state))
    {
        const std::size_t index = static_cast<std::size_t>(state);
        return (m_IsMirrorSelected[index] && m_MirrorClips[index]) ? m_MirrorClips[index] : m_Clips[index];
    }
    return nullptr;
}

DirectX::SimpleMath::Vector3 LucianAnimationController::SampleNodePosition(
    const Skeleton& skeleton, State state, float clipRatio, int nodeIndex) const
{
    using namespace DirectX::SimpleMath;
    const std::shared_ptr<const AnimationClip> clip = GetClip(state);
    if (!clip) return Vector3::Zero;

    Matrix model = Matrix::Identity;
    for (int index = nodeIndex; index >= 0; index = skeleton.Nodes[index].ParentIndex)
    {
        const AnimationTransform local = clip->SampleTransform(index, clip->Duration * clipRatio, skeleton.Nodes[index].Local);
        model *= Matrix::CreateScale(local.Scale) * Matrix::CreateFromQuaternion(local.Rotation) * Matrix::CreateTranslation(local.Position);
    }
    return (model * skeleton.RootInverse).Translation();
}

const char* LucianAnimationController::GetAnimationStateName(State state)
{
    return LucianAnimationTransitions::GetAnimationStateName(state);
}

bool LucianAnimationController::IsLooping(State state) const
{
    const LucianAnimationDefinition* definition = (m_AnimationDefinitions) ? m_AnimationDefinitions->Find(state) : nullptr;
    return definition && definition->IsLooping;
}

float LucianAnimationController::GetPlaybackSpeed(State state) const
{
    const LucianPlaybackSettings* playback = FindAppliedPlayback(state);
    if (playback)
    {
        return playback->PlaybackSpeed;
    }
    return 1.0f;
}

const LucianPlaybackSettings* LucianAnimationController::FindAppliedPlayback(State state) const
{
    if (m_Playbacks && IsValid(state))
    {
        return &(*m_Playbacks)[static_cast<std::size_t>(state)];
    }
    return nullptr;
}

float LucianAnimationController::GetFullClipSeconds(State state) const
{
    const std::shared_ptr<const AnimationClip> clip = GetClip(state);
    const float speed = GetPlaybackSpeed(state);
    if (clip && clip->TicksPerSecond > 0.0 && speed > 0.0f)
    {
        return static_cast<float>(clip->Duration / (clip->TicksPerSecond * speed));
    }
    return 0.0f;
}

bool LucianAnimationController::IsVictoryAnimationAvailable(const std::string& name) const
{
    const std::optional<State> state = FindAnimationStateByName(name);
    return state && HasAnimationClip(*state);
}
