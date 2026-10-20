#pragma once

#include <array>
#include <span>
#include <string>
#include "Animator.h"
#include "FootIK.h"
#include "LucianAnimationDefinition.h"
#include "LucianAnimationTransitions.h"

class Transform;
struct StageCollisionData;

// Lucian の素材一覧と再生設定を持つ。行動の可否や入力はキャラクター側が判断する。
class LucianAnimationController final
{
public:
    using State = LucianAnimationState;
    static constexpr std::size_t kStateCount = static_cast<std::size_t>(State::Count);

    struct RootMotionDelta
    {
        DirectX::SimpleMath::Vector3 Translation = DirectX::SimpleMath::Vector3::Zero;
        float Yaw = 0.0f;
    };

    // skeleton は共有モデルが所有し、このコントローラーより長く生存する。
    // animations は所有者が保持し、このコントローラーより長く生存する。
    bool Initialize(
        const std::string& modelPath,
        const Skeleton& skeleton,
        const LucianAnimationDefinitionSet& animations,
        const FootIK::Settings& footIK,
        std::string& error);
    void RefreshPlaybackSettings();
    void Update(float deltaTime);
    // RunTurn180 の水平移動・旋回を一度だけ消費する。
    RootMotionDelta ConsumeRootMotionDelta();
    void RebaseBlendSource(const DirectX::SimpleMath::Matrix& modelTransform);
    void RebaseEarlyBlendSource(const DirectX::SimpleMath::Matrix& modelTransform);
    void ApplyFootIK(bool isGrounded, const Transform& transform, const StageCollisionData& stageCollision);
    const FootIK::DebugLegs& GetFootIKDebugLegs() const { return m_FootIKDebugLegs; }
    void BeginFrame() { m_TriggeredEvents.clear(); }
    std::span<const AnimationPlaybackEvent> GetTriggeredEvents() const { return m_TriggeredEvents; }
    AnimationPlaybackId GetPlaybackId() const { return m_Animator.GetPlaybackId(); }
    // 同じ状態への要求では再生を巻き戻さない。再開には PlayStateImmediately を使う。
    // true は開始済み。false の待機要求は GetPendingState で確認する。
    bool TransitionTo(State state);
    bool TransitionTo(State state, float blendSeconds);
    bool TransitionTo(State state, const AnimationTransitionSettings& settings);
    // 次動作の候補だけを先に表示する。正式動作の時間・終了判定は変えない。
    void PrepareEarlyTransition(std::optional<State> next);
    void CancelEarlyTransition();
    // 開始位置を指定して正式再生をやり直す。イベントもその位置から進める。
    bool PlayStateImmediately(State state);
    bool PlayStateImmediately(State state, float startNormalizedTime);
    bool IsAtHoldTime() const;
#if defined(_DEBUG)
    const LucianAnimationTransitions& GetTransitionOverrides() const { return m_Transitions; }
    void SetTransitionOverrides(const LucianAnimationTransitions& settings) { m_Transitions = settings; }
#endif
    AnimationTransitionSettings GetTransitionSettings(State from, State to) const;
    bool SetTransitionSettings(State from, State to, const AnimationTransitionSettings& settings) { return m_Transitions.Set(from, to, settings); }
    void ResetTransitionSettings(State from, State to) { m_Transitions.Reset(from, to); }
    void ResetAllTransitionSettings() { m_Transitions.ResetAll(); }
    bool LoadTransitionSettings(const std::string& path, std::string& error) { return m_Transitions.Load(path, error); }
#if defined(_DEBUG)
    bool SaveTransitionSettings(const std::string& path, std::string& error) const { return m_Transitions.Save(path, error); }
#endif
    // Pending はまだ表示も動作も切り替えていない要求。動作側が開始を同期する。
    std::optional<State> GetPendingState() const { return m_Pending ? std::optional(m_Pending->To) : std::nullopt; }
    bool TryStartPendingTransition();
    void CancelPendingTransition() { m_Pending.reset(); }
    State GetTransitionSource() const { return IsTransitioning() ? m_TransitionSource : GetDisplayState(); }
#if defined(_DEBUG)
    bool StartPreview(State from);
    void StopPreview(State idle);
    void SeekPreview(float normalizedTime);
    bool IsPreviewing() const { return m_Previewing; }
#else
    // 通常版ではプレビュー状態を持たず、動作側の判定を共用する。
    bool IsPreviewing() const { return false; }
#endif
    bool HasState(State state) const;
    std::shared_ptr<const AnimationClip> GetClip(State state) const;
    static const char* GetStateName(State state);
    bool GetLooping(State state) const;
    float GetPlaybackSpeed(State state) const;
    float GetDurationSeconds(State state) const;
    // 動作規則用。先行表示しても、正式動作の状態・時間を返す。
    State GetState() const { return m_State; }
    float GetNormalizedTime() const { return m_Animator.GetNormalizedTime(); }
    State GetDisplayState() const { return m_DisplayAnimator ? m_DisplayState : m_State; }
    float GetDisplayNormalizedTime() const { return GetPoseAnimator().GetNormalizedTime(); }
    bool IsTransitioning() const { return GetPoseAnimator().IsBlending(); }
    float GetTransitionProgress() const { return GetPoseAnimator().GetBlendProgress(); }
    bool HasFinished() const { return m_Animator.IsPlaybackFinished(); }
    const std::vector<DirectX::SimpleMath::Matrix>& GetBoneMatrices() const { return GetPoseAnimator().GetBoneMatrices(); }
    DirectX::SimpleMath::Matrix GetNodeModelMatrix(int nodeIndex) const
    { return GetPoseAnimator().GetNodeModelMatrix(nodeIndex); }
private:
    struct PendingTransition { State From; State To; float SourceProgress; };
    bool RequestTransition(State state, const AnimationTransitionSettings& settings);
    bool BeginTransition(State state, const AnimationTransitionSettings& settings);
    void CorrectPose(Animator& animator, State state);
    Animator& GetPoseAnimator() { return m_DisplayAnimator ? *m_DisplayAnimator : m_Animator; }
    const Animator& GetPoseAnimator() const { return m_DisplayAnimator ? *m_DisplayAnimator : m_Animator; }
    void ResetRootMotion();
    LucianAnimationTransitions m_Transitions;
    std::optional<PendingTransition> m_Pending;
    State m_TransitionSource = State::Idle;
#if defined(_DEBUG)
    bool m_Previewing = false;
#endif
    std::array<std::shared_ptr<const AnimationClip>, kStateCount> m_Clips;
    const LucianAnimationDefinitionSet* m_AnimationDefinitions = nullptr;
    std::vector<AnimationPlaybackEvent> m_TriggeredEvents;
    Animator m_Animator;
    // 先行表示が必要な間だけ CPU 姿勢を別再生する。資源は元 Animator と共有する。
    std::optional<Animator> m_DisplayAnimator;
    State m_DisplayState = State::Idle;
    bool m_DisplayAlignedToAction = false;
    FootIK m_FootIK;
    FootIK::DebugLegs m_FootIKDebugLegs{};
    State m_State = State::Idle;
    int m_RootMotionNodeIndex = -1;
    bool m_RootMotionInitialized = false;
    DirectX::SimpleMath::Vector3 m_RootMotionAnchor = DirectX::SimpleMath::Vector3::Zero;
    DirectX::SimpleMath::Vector3 m_PreviousRootPosition = DirectX::SimpleMath::Vector3::Zero;
    float m_PreviousRootYaw = 0.0f;
    float m_RootYaw = 0.0f;
    RootMotionDelta m_RootMotionDelta{};
};
