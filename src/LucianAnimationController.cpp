#include "LucianAnimationController.h"

#include <utility>
#include <cmath>
#include <filesystem>
#include "ResourceManager.h"
#include "Transform.h"

LucianAnimationSettings::LucianAnimationSettings()
    : Loop(false),
      PlaybackSpeed(1.0f),
      BlendSeconds(0.15f),
      FootIKEnabled(true),
      FootIKSearchDown(0.0f),
      FootIKContactRange(0.0f),
      ModelYawOffsetDegrees(0.0f)
{
}

// アニメーションの調整値はここで編集する。ヘッダー変更による再コンパイルを避ける。
LucianAnimations::LucianAnimations()
{
    Idle.AnimationFile = "DX11_Lucian_SF_Idel_Anim.fbx";
    Idle.Loop = true;
    Idle.FootIKContactRange = 0.75f;

    CombatIdle.AnimationFile = "DX11_Lucian_SF_Sword_Idle_Anim.fbx";
    CombatIdle.Loop = true;
    CombatIdle.BlendSeconds = 0.15f;
    //CombatIdle.FootIKSearchDown = 0.75f;
    CombatIdle.FootIKContactRange = 0.75f;

    Walk.AnimationFile = "DX11_Lucian_SF_Jog_Fwd_Loop_Anim.fbx";
    Walk.Loop = true;
    Walk.PlaybackSpeed = 0.6f;

    Jog.AnimationFile = "DX11_Lucian_SF_Jog_Fwd_Loop_Anim.fbx";
    Jog.Loop = true;
    Jog.PlaybackSpeed = 1.2f;

    Run.AnimationFile = "DX11_Lucian_SF_RunFast_Anim.fbx";
    Run.Loop = true;
    Run.PlaybackSpeed = 1.2f;

    RunTurn180.AnimationFile = "DX11_Lucian_SF_RunTurnL180_Anim.fbx";
    RunTurn180.PlaybackSpeed = 1.5f;

    DashForward.AnimationFile = "DX11_Lucian_SF_DashFoward_Anim.fbx";
    DashForward.FootIKEnabled = false;

    DashBackward.AnimationFile = "DX11_Lucian_SF_DashBackward_Anim.fbx";
    DashBackward.ModelYawOffsetDegrees = 90.0f;

    // 判定窓は V1 の 0.20～0.65 を初期値として使う。前進窓とは独立。
    // イベント名と位置をここで編集する。再生中の変更は次回開始から反映する。
    AttackA.AnimationFile = "DX11_Lucian_SF_Sword_Regular_A_Anim.fbx";
    AttackA.Events = {{0.20, "HitboxOn"}, {0.65, "HitboxOff"}};

    AttackARecovery.AnimationFile = "DX11_Lucian_SF_Sword_Regular_A_Rec_Anim.fbx";

    AttackB.AnimationFile = "DX11_Lucian_SF_Sword_Regular_B_Anim.fbx";
    AttackB.Events = {{0.20, "HitboxOn"}, {0.65, "HitboxOff"}};

    AttackBRecovery.AnimationFile = "DX11_Lucian_SF_Sword_Regular_B_Rec_Anim.fbx";

    AttackC.AnimationFile = "DX11_Lucian_SF_Sword_Regular_C_Anim.fbx";
    AttackC.PlaybackSpeed = 1.2f;
    AttackC.Events = {{0.20, "HitboxOn"}, {0.65, "HitboxOff"}};

    JumpStart.AnimationFile = "DX11_Lucian_SF_NinjaJump_Start_Anim.fbx";

    AirIdle.AnimationFile = "DX11_Lucian_SF_NinjaJump_Idle_Loop_Anim.fbx";
    AirIdle.Loop = true;

    Land.AnimationFile = "DX11_Lucian_SF_NinjaJump_Land_Anim.fbx";
    Land.PlaybackSpeed = 1.5f;
}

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

bool LucianAnimationController::Initialize(const std::string& modelPath, const Skeleton& skeleton, const LucianAnimations& animations, std::string& error)
{
    error.clear();
    std::array<std::shared_ptr<const AnimationClip>, kStateCount> clips;
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    for (std::size_t i = 0; i < kStateCount; ++i)
    {
        const std::string path = std::string("assets/model/DrHeart_Lucian_SF/") + animations.Find(static_cast<State>(i))->AnimationFile;
        clips[i] = resources->LoadAnimationClip(modelPath, path, error);
        if (!clips[i])
        {
            error = std::string("Lucian animation ") + GetStateName(static_cast<State>(i)) + ": " + error;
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
    m_Animations = &animations;
#if defined(_DEBUG)
    m_Previewing = false;
#endif
    m_Transitions.ResetAll();
    std::string settingsPath, settingsError;
    std::error_code fileError;
    if (ResourceManager::ResolvePath(LucianAnimationTransitions::kDefaultPath, settingsPath, settingsError) &&
        std::filesystem::exists(std::filesystem::path(std::u8string(settingsPath.begin(), settingsPath.end())), fileError) &&
        !LoadTransitionSettings(settingsPath, settingsError)) OutputDebugStringA((settingsError + "\n").c_str());
    return PlayStateImmediately(State::Idle);
}

void LucianAnimationController::Update(float deltaTime)
{
    if (!m_Animations) return;
    if (IsPreviewing()) TryStartPendingTransition();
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
    else if (m_Animations->Find(state)->ModelYawOffsetDegrees != 0.0f)
    {
        // この素材の 90 度の向き補正はモデル空間で行い、Actor の向きは変更しない。
        const Matrix correction = Matrix::CreateRotationY(DirectX::XMConvertToRadians(m_Animations->Find(state)->ModelYawOffsetDegrees) * animator.GetBlendWeight());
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
    if (!isGrounded || !m_FootIK.IsInitialized() || !m_Animations || !m_Animations->Find(displayState)->FootIKEnabled) return;
    const Matrix actorWorld = transform.GetWorldMatrix();
    const LucianAnimationSettings& settings = *m_Animations->Find(displayState);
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
    if (!m_Animations) return;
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
    if (!m_DisplayAnimator) m_DisplayAnimator = m_Animator;
    const bool freezeSource = source == State::RunTurn180 || m_Animations->Find(source)->ModelYawOffsetDegrees != 0.0f;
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
    return RequestTransition(state, settings);
}

AnimationTransitionSettings LucianAnimationController::GetTransitionSettings(State from, State to) const
{
    if (const std::optional<AnimationTransitionSettings> settings = m_Transitions.Find(from, to)) return *settings;
    AnimationTransitionSettings settings;
    if (m_Animations && IsValid(to)) settings.BlendSeconds = m_Animations->Find(to)->BlendSeconds;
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
    BeginTransition(state, settings);
    return true;
}

bool LucianAnimationController::TryStartPendingTransition()
{
    if (!m_Pending) return false;
    if (m_Pending->From != m_State || !HasState(m_Pending->To)) { CancelPendingTransition(); return false; }
    return TransitionTo(m_Pending->To);
}

void LucianAnimationController::BeginTransition(State state, const AnimationTransitionSettings& settings)
{
    CancelPendingTransition();
    const State source = GetDisplayState();
    // 先行表示した目標へ正式に移る際は、表示を巻き戻さない。
    if (m_DisplayAnimator && m_DisplayState != state)
    {
        const bool freezeDisplaySource = source == State::RunTurn180 || m_Animations->Find(source)->ModelYawOffsetDegrees != 0.0f;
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
    const bool freezeSourcePose = m_State == State::RunTurn180 || m_Animations->Find(m_State)->ModelYawOffsetDegrees != 0.0f;
    const bool preserveSourcePose = freezeSourcePose || settings.PreserveCurrentPose;
    m_Animator.BlendTo(
        GetClip(state),
        settings.BlendSeconds,
        preserveSourcePose,
        settings.Curve,
        GetLooping(state),
        GetPlaybackSpeed(state),
        settings.TargetStartNormalizedTime,
        m_Animations->Find(state)->Events);
    m_State = state;
    ResetRootMotion();
}

bool LucianAnimationController::PlayStateImmediately(State state)
{
    if (!HasState(state)) return false;
    CancelPendingTransition();
    m_DisplayAnimator.reset();
    m_Animator.Play(GetClip(state), GetLooping(state), GetPlaybackSpeed(state), 0.0f, m_Animations->Find(state)->Events);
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
    CancelPendingTransition();
    m_DisplayAnimator.reset();
    m_Animator.Play(GetClip(m_State), GetLooping(m_State), GetPlaybackSpeed(m_State), normalizedTime, m_Animations->Find(m_State)->Events);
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
    const LucianAnimationSettings* settings = m_Animations ? m_Animations->Find(state) : nullptr;
    return settings && settings->Loop;
}

float LucianAnimationController::GetPlaybackSpeed(State state) const
{
    const LucianAnimationSettings* settings = m_Animations ? m_Animations->Find(state) : nullptr;
    return settings ? settings->PlaybackSpeed : 1.0f;
}

float LucianAnimationController::GetDurationSeconds(State state) const
{
    const std::shared_ptr<const AnimationClip> clip = GetClip(state);
    const float speed = GetPlaybackSpeed(state);
    return (clip && clip->TicksPerSecond > 0.0 && speed > 0.0f)
        ? static_cast<float>(clip->Duration / (clip->TicksPerSecond * speed)) : 0.0f;
}
