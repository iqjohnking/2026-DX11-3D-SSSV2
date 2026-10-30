#pragma once

#include <array>
#include <span>
#include <string>
#include "Graphics/Animation/Animator.h"
#include "Graphics/Animation/FootIK.h"
#include "Object/Character/Lucian/Animation/LucianAnimationDefinition.h"
#include "Object/Character/Lucian/Animation/LucianAnimationTransitions.h"

class Transform;
struct StageCollisionData;
struct LucianActionSettingsSet;

// Lucian の素材一覧と再生設定を持つ。行動の可否や入力はキャラクター側が判断する。
class LucianAnimationController final
{
public:
    using State = LucianAnimationState;
    static constexpr std::size_t kStateCount = static_cast<std::size_t>(State::Count);
    // アニメーション状態ごとの再生方法。動作の設定から所有者が作り、このコントローラーは読むだけ。
    using PlaybackTable = std::array<LucianPlaybackSettings, kStateCount>;

    struct RootMotionDelta
    {
        DirectX::SimpleMath::Vector3 Translation = DirectX::SimpleMath::Vector3::Zero;
        float Yaw = 0.0f;
    };

    // skeleton は共有モデルが所有し、このコントローラーより長く生存する。
    // animations と playbacks は所有者が保持し、このコントローラーより長く生存する。
    bool Initialize(
        const std::string& modelPath,
        const Skeleton& skeleton,
        const LucianAnimationDefinitionSet& animations,
        const PlaybackTable& playbacks,
        const FootIK::Settings& footIK,
        std::string& error);
#if defined(_DEBUG)
    // 編集用に準備したコントローラーを採用するとき、所有者の長寿命データへ借用先を戻す。
    void RebindEditorSettings(const LucianAnimationDefinitionSet& animations, const PlaybackTable& playbacks)
    {
        m_AnimationDefinitions = &animations;
        m_Playbacks = &playbacks;
    }
#endif
    bool ValidateActionEvents(const LucianActionSettingsSet& actions, std::string& error) const;
    void RefreshPlaybackSettings();
    void Update(float deltaTime);
    bool IsVictoryAnimationAvailable(const std::string& name) const;
    bool PlayVictory(const std::string& name, float blendSeconds, float speed);
    // RunTurn180 の水平移動・旋回を一度だけ消費する。
    RootMotionDelta ConsumeRootMotionDelta();
    void RebaseBlendSource(const DirectX::SimpleMath::Matrix& modelTransform);
    void RebaseEarlyBlendSource(const DirectX::SimpleMath::Matrix& modelTransform);
    void ApplyFootIK(bool isGrounded, const Transform& transform, const StageCollisionData& stageCollision);
    const FootIK::DebugLegs& GetFootIKDebugLegs() const { return m_FootIKDebugLegs; }
    const Animator::PlaybackStep& GetPlaybackStep() const { return m_Animator.GetPlaybackStep(); }
    AnimationPlaybackId GetPlaybackId() const { return m_Animator.GetPlaybackId(); }
    // 同じ状態への要求では再生を巻き戻さない。混合して再開するには RestartTransition を使う。
    // true は開始済み。false は無効な要求（Debug のプレビューでは Early の出口待ち）。
    bool TransitionTo(State state);
    bool TransitionTo(State state, const AnimationTransitionSettings& settings);
    // 同じ状態でも現在の姿勢から先頭へ混合し直す。別の状態では TransitionTo と同じ。
    bool RestartTransition(State state, const AnimationTransitionSettings& settings);
    // 次動作の候補だけを先に表示する。正式動作の時間・終了判定は変えない。
    // targetStartNormalizedTime は動作の段階へ移るときの開始位置。nullopt は転場設定に従う。
    void PrepareEarlyTransition(std::optional<State> next, std::optional<float> targetStartNormalizedTime);
    void CancelEarlyTransition();
    // 開始位置を指定して正式再生をやり直す。動作イベントはここでは扱わない。
    bool PlayStateImmediately(State state);
    bool PlayStateImmediately(State state, float startNormalizedTime);
    bool IsAtHoldTime() const;
#if defined(_DEBUG)
    // 既定値と個別の組み合わせを合わせた転場設定。編集器の即時反映に使う。
    const LucianAnimationTransitions& GetTransitions() const { return m_Transitions; }
    void SetTransitions(const LucianAnimationTransitions& settings) { m_Transitions = settings; }
#endif
    // 個別の組み合わせがなければ既定値を返す。開始位置の既定は動作の再生方法に従う。
    AnimationTransitionSettings GetTransitionSettings(State from, State to) const;
#if defined(_DEBUG)
    // プレビューで Early の出口を待っている目標。実ゲームの転場は待たない。
    std::optional<State> GetPreviewPendingState() const { return m_PreviewPending ? std::optional(m_PreviewPending->To) : std::nullopt; }
#endif
    State GetTransitionSource() const { return IsTransitioning() ? m_TransitionSource : GetDisplayState(); }
#if defined(_DEBUG)
    bool StartPreview(State from);
    void StopPreview(State idle);
    void SeekPreview(float normalizedTime);
    bool IsPreviewing() const { return m_IsPreviewing; }
#else
    // 通常版ではプレビュー状態を持たず、動作側の判定を共用する。
    bool IsPreviewing() const { return false; }
#endif
    bool HasAnimationClip(State state) const;
    std::shared_ptr<const AnimationClip> GetClip(State state) const;
    static const char* GetStateName(State state);
    bool IsLooping(State state) const;
    float GetPlaybackSpeed(State state) const;
    float GetDurationSeconds(State state) const;
    // 動作規則用。先行表示しても、正式動作の状態・時間を返す。
    State GetState() const { return m_State; }
    float GetNormalizedTime() const { return m_Animator.GetNormalizedTime(); }
    State GetDisplayState() const { return m_DisplayAnimator ? m_DisplayState : m_State; }
    float GetDisplayNormalizedTime() const { return GetPoseAnimator().GetNormalizedTime(); }
    bool IsTransitioning() const { return GetPoseAnimator().IsBlending(); }
    float GetTransitionProgress() const { return GetPoseAnimator().GetBlendProgress(); }
    bool IsFinished() const { return m_Animator.IsPlaybackFinished(); }
    const std::vector<DirectX::SimpleMath::Matrix>& GetBoneMatrices() const { return GetPoseAnimator().GetBoneMatrices(); }
    DirectX::SimpleMath::Matrix GetNodeModelMatrix(int nodeIndex) const
    { return GetPoseAnimator().GetNodeModelMatrix(nodeIndex); }
private:
    bool RequestTransition(State state, const AnimationTransitionSettings& settings);
    bool BeginTransition(State state, const AnimationTransitionSettings& settings);
    void CorrectPose(Animator& animator, State state);

    Animator& GetPoseAnimator() { return m_DisplayAnimator ? *m_DisplayAnimator : m_Animator; }
    const Animator& GetPoseAnimator() const { return m_DisplayAnimator ? *m_DisplayAnimator : m_Animator; }
    void ResetRootMotion();
    const LucianPlaybackSettings* FindPlayback(State state) const;
    LucianAnimationTransitions m_Transitions;
    State m_TransitionSource = State::Idle;
#if defined(_DEBUG)
    bool m_IsPreviewing = false;
    struct PreviewTransition { State From; State To; float SourceProgress; };
    std::optional<PreviewTransition> m_PreviewPending;
    bool TryStartPreviewTransition();
    void CancelPreviewTransition() { m_PreviewPending.reset(); }
#else
    void CancelPreviewTransition() {}
#endif
    std::array<std::shared_ptr<const AnimationClip>, kStateCount> m_Clips;
    const LucianAnimationDefinitionSet* m_AnimationDefinitions = nullptr;
    const PlaybackTable* m_Playbacks = nullptr;
    Animator m_Animator;
    std::optional<float> m_VictorySpeed;
    // 先行表示が必要な間だけ CPU 姿勢を別再生する。資源は元 Animator と共有する。
    std::optional<Animator> m_DisplayAnimator;
    State m_DisplayState = State::Idle;
    bool m_IsDisplayAlignedToAction = false;
    FootIK m_FootIK;
    FootIK::DebugLegs m_FootIKDebugLegs{};
    State m_State = State::Idle;
    int m_RootMotionNodeIndex = -1;
    bool m_IsRootMotionInitialized = false;
    DirectX::SimpleMath::Vector3 m_RootMotionAnchor = DirectX::SimpleMath::Vector3::Zero;
    DirectX::SimpleMath::Vector3 m_PreviousRootPosition = DirectX::SimpleMath::Vector3::Zero;
    float m_PreviousRootYaw = 0.0f;
    float m_RootYaw = 0.0f;
    RootMotionDelta m_RootMotionDelta{};
};
