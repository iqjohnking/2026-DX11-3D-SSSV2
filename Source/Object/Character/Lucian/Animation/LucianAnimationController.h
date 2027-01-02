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

/// Lucian の素材を読み込み、表示用の Animator と動作用の再生時計を管理する。入力と動作の開始条件は動作コントローラーで扱う。
class LucianAnimationController final
{
public:
    using State = LucianAnimationState;
    static constexpr std::size_t kAnimationStateCount = static_cast<std::size_t>(State::Count);
    /// Animation状態ごとの再生方法。Actionの設定から所有者が作り、このコントローラーは読むだけ。
    using PlaybackTable = std::array<LucianPlaybackSettings, kAnimationStateCount>;

    struct RootMotionDelta
    {
        DirectX::SimpleMath::Vector3 Translation = DirectX::SimpleMath::Vector3::Zero;
        float Yaw = 0.0f;
    };

    /// skeleton は共有モデルが所有し、このコントローラーより長く生存する。
    /// animationDefinitions と playbacks を借用する。借用中は元のデータを保持する。
    bool Initialize(
        const std::string& modelPath,
        const Skeleton& skeleton,
        const LucianAnimationDefinitionSet& animationDefinitions,
        const PlaybackTable& playbacks,
        const FootIK::Settings& footIK,
        std::string& error);
#if defined(_DEBUG)
    /// 編集用に準備したコントローラーを採用するとき、所有者の長寿命データへ借用先を戻す。
    void RebindDefinitionsAndPlaybacks(const LucianAnimationDefinitionSet& animationDefinitions, const PlaybackTable& playbacks)
    {
        m_AnimationDefinitions = &animationDefinitions;
        m_Playbacks = &playbacks;
    }
#endif
    bool ValidateActionEvents(const LucianActionSettingsSet& actionSettingsSet, std::string& error) const;
    /// 動作用の再生時計と表示用の Animator に速度・停止位置・ループを反映する。先行表示は表示中の素材の設定に従う。
    void ApplyPlaybackToAnimators();
    void Update(float deltaTime);
    bool IsVictoryAnimationAvailable(const std::string& name) const;
    bool PlayVictory(const std::string& name, float blendSeconds, float speed);
    /// 勝利アニメーションの表示と再生時計を最後のフレームへ移す。
    void FinishVictory();
    bool IsVictoryPlaying() const { return m_PlayingVictorySpeed.has_value(); }
    /// RunTurn180・RunToStop の今回の Hips の水平移動（モデル空間）と旋回（RunTurn180 だけ）を一度だけ受け取る。
    /// 移動はまだ Actor の向きと拡縮を掛けていない。ワールドへの変換は Action 側（UpdateRootMotionRotationAndVelocity）が行う。
    RootMotionDelta ConsumeRootMotionDelta();
    // 特例（RunToStop だけ）：今の素材の Root Motion を姿勢より何秒遅らせるか。素材を切り替えると 0 に戻る。
    void SetRootMotionDelaySeconds(float seconds) { m_RootMotionDelaySeconds = (seconds > 0.0f) ? seconds : 0.0f; }
    /// 鏡像版のある素材（RunToStop）で、次に再生する方を選ぶ。今の表示姿勢で前へ振り出している足（次に着地する足）と、
    /// 素材の開始時に前へ振り出している足が同じ方にする。位置だけで選ぶと、着地して後ろへ蹴っている足を
    /// 前へ蹴り戻すことがある。鏡像版が無ければ何もしない。
    void SelectClipBySwingFoot(State state);
    // 元の素材に戻す（前方ダッシュの終わりは毎回同じ姿勢なので、元の素材で整えてある）。
    void SelectOriginalClip(State state) { m_IsMirrorSelected[static_cast<std::size_t>(state)] = false; }
    // RunToStop の出だし（先頭 0.1 秒の平均）の水平の速さ。モデル空間の単位/秒で、適用中の再生速度を掛ける。
    float GetRunToStopStartSpeed() const { return m_RunToStopStartSpeed * GetPlaybackSpeed(State::RunToStop); }
    void RebaseBlendSource(const DirectX::SimpleMath::Matrix& modelTransform);
    void RebaseEarlyBlendSource(const DirectX::SimpleMath::Matrix& modelTransform);
    /// deltaTime は腰の下げ量を滑らかにするために使う。瞬間移動や初期化では 0 を渡す。
    void ApplyFootIK(bool isGrounded, const Transform& transform, const StageCollisionData& stageCollision, float deltaTime);
    const FootIK::DebugLegs& GetFootIKDebugLegs() const { return m_FootIKDebugLegs; }
    /// Action時計の今回の通過範囲。表示用の Animator が先行表示で別の素材を再生していても、正式Actionの素材の範囲を返す。
    const Animator::PlaybackStep& GetPlaybackStep() const { return m_ActionClock.Step; }
    AnimationPlaybackId GetPlaybackId() const { return m_Animator.GetPlaybackId(); }
    /// 同じ状態への要求では再生を巻き戻さない。混合して再開するには RestartTransition を使う。
    /// 切替に成功した場合や、すでに同じ状態の場合は true。無効な要求や、デバッグのプレビューで先行表示の開始を待つ間は false。
    bool TransitionTo(State state);
    bool TransitionTo(State state, const AnimationTransitionSettings& settings);
    /// 同じ状態でも設定の開始位置から再生し直し、現在のアニメーションと混ぜる。別の状態では TransitionTo と同じ。
    bool RestartTransition(State state, const AnimationTransitionSettings& settings);
    /// 次Actionの候補だけを先に表示する。正式Actionの時間・終了判定は変えない。
    /// targetStartClipRatio はActionのPhaseへ移るときの開始位置。nullopt は遷移設定に従う。
    /// secondsUntilPhaseEnd は正式ActionのPhaseが終わるまでの秒数（BeforeEnd の判定用）。決まらないPhaseは nullopt。
    void PrepareEarlyTransition(std::optional<State> nextAnimation, std::optional<float> targetStartClipRatio,
        std::optional<float> secondsUntilPhaseEnd);
    void CancelEarlyTransition();
    /// 再生設定の開始位置から、混合せずに表示と動作用の時計の再生を始める。
    bool PlayAnimationImmediately(State state);
    /// 指定したクリップ内の位置から、混合せずに表示と動作用の時計の再生を始める。
    bool PlayAnimationImmediately(State state, float startClipRatio);
    bool IsAtStopClipRatio() const;
#if defined(_DEBUG)
    // 既定値と個別の組み合わせを合わせた遷移設定。エディターの即時反映に使う。
    const LucianAnimationTransitions& GetTransitions() const { return m_Transitions; }
    void SetTransitions(const LucianAnimationTransitions& settings) { m_Transitions = settings; }
#endif
    /// 個別の組み合わせがなければ既定値を返す。開始位置の既定はActionの再生方法に従う。
    AnimationTransitionSettings GetTransitionSettings(State fromAnimation, State toAnimation) const;
#if defined(_DEBUG)
    // プレビューで Early の出口を待っている目標。実ゲームの遷移は待たない。
    std::optional<State> GetPreviewPendingAnimation() const
    {
        if (m_PreviewPending)
        {
            return m_PreviewPending->To;
        }
        return std::nullopt;
    }
#endif
    State GetTransitionSource() const
    {
        if (IsTransitioning())
        {
            return m_TransitionSource;
        }
        return GetDisplayAnimationState();
    }
#if defined(_DEBUG)
    bool StartPreview(State fromAnimation);
    void StopPreview(State returnAnimation);
    void SeekPreview(float clipRatio);
    bool IsPreviewing() const { return m_IsPreviewing; }
#else
    // 通常版ではプレビュー状態を持たず、Action側の判定を共用する。
    bool IsPreviewing() const { return false; }
#endif
    bool HasAnimationClip(State state) const;
    std::shared_ptr<const AnimationClip> GetClip(State state) const;
    static const char* GetAnimationStateName(State state);
    bool IsLooping(State state) const;
    float GetPlaybackSpeed(State state) const;
    /// その状態の再生速度で素材全体を再生する秒数。有効な素材、フレームレート、再生速度がそろわなければ 0。
    float GetFullClipSeconds(State state) const;
    // Action規則用。先行表示しても、正式Actionの状態・時間を返す。時間は Action時計（m_ActionClock）から読み、Animator は読まない。
    State GetAnimationState() const { return m_AnimationState; }
    float GetClipRatio() const { return m_ActionClock.GetNormalizedTime(); }
    State GetDisplayAnimationState() const
    {
        if (m_IsEarlyDisplay)
        {
            return m_DisplayAnimationState;
        }
        return m_AnimationState;
    }
    // ここから下は表示（Animator）の値。Actionの判定には使わない。
    float GetDisplayClipRatio() const { return m_Animator.GetNormalizedTime(); }
    bool IsTransitioning() const { return m_Animator.IsBlending(); }
    float GetTransitionProgress() const { return m_Animator.GetBlendProgress(); }
    // 勝利演出の終了判定用。勝利演出は先行表示を持たないので、Animator とAction時計は同じ位置にある。
    bool IsFinished() const { return m_Animator.IsPlaybackFinished(); }
    const std::vector<DirectX::SimpleMath::Matrix>& GetBoneMatrices() const { return m_Animator.GetBoneMatrices(); }
    DirectX::SimpleMath::Matrix GetNodeModelMatrix(int nodeIndex) const
    { return m_Animator.GetNodeModelMatrix(nodeIndex); }
    /// 素材の clipRatio（0～1）での骨の位置（モデル空間）。表示中の姿勢には触れない。素材がなければ原点。
    DirectX::SimpleMath::Vector3 SampleNodePosition(const Skeleton& skeleton, State state, float clipRatio, int nodeIndex) const;
    /// 表示中の姿勢へ後処理を重ねる。Foot IK と同じく、再生の更新の後に呼ぶ。
    void ModifyLocalPose(const std::function<void(const Skeleton&, std::vector<DirectX::SimpleMath::Matrix>&)>& modifier)
    { m_Animator.ModifyLocalPose(modifier); }
private:
    // 素材の Hips の水平位置と旋回を、読み込み時に一定間隔で取った表。Root Motion の移動はすべてここから引く。
    struct RootCurve
    {
        const AnimationClip* Clip = nullptr;
        std::vector<DirectX::SimpleMath::Vector3> Positions;
        std::vector<float> Yaws;
        // normalizedTime（0～1）の Hips の位置と旋回。間は線形に補う。
        void Sample(float normalizedTime, DirectX::SimpleMath::Vector3& position, float& yaw) const;
    };
    bool RequestTransition(State state, const AnimationTransitionSettings& settings);
    bool BeginTransition(State state, const AnimationTransitionSettings& settings);
    void CorrectPose(State state);

    void ResetRootMotion();
    // 先行表示をやめる。表示用の腰の固定位置も一緒に捨てる（先行表示の間だけ意味を持つ）。
    void ClearEarlyDisplay()
    {
        m_IsEarlyDisplay = false;
        m_EarlyStopRootAnchor.reset();
    }
    // 表示中の素材の Hips の水平位置を固定する位置。Root Motion を使わない姿勢では nullopt。
    std::optional<DirectX::SimpleMath::Vector3> FindHipsAnchor(State state) const;
    const RootCurve* FindRootCurve(const AnimationClip* clip) const;
    // キャラクターが持つ適用中の Playback 表（m_Playbacks）から読む。
    const LucianPlaybackSettings* FindAppliedPlayback(State state) const;
    LucianAnimationTransitions m_Transitions;
    State m_TransitionSource = State::Idle;
#if defined(_DEBUG)
    bool m_IsPreviewing = false;
    struct PreviewTransition { State From; State To; };
    std::optional<PreviewTransition> m_PreviewPending;
    bool TryStartPreviewTransition();
    void CancelPreviewTransition() { m_PreviewPending.reset(); }
#else
    void CancelPreviewTransition() {}
#endif
    std::array<std::shared_ptr<const AnimationClip>, kAnimationStateCount> m_Clips;
    // 左右を鏡像にした素材（無ければ nullptr）と、どちらを再生するか。
    std::array<std::shared_ptr<const AnimationClip>, kAnimationStateCount> m_MirrorClips;
    std::array<bool, kAnimationStateCount> m_IsMirrorSelected{};
    // 元の素材の開始時に、左足のほうが前（モデル空間の -Z）へ速く動いているか（振り出している足）。鏡像版は逆になる。
    std::array<bool, kAnimationStateCount> m_IsLeftFootSwingingAtStart{};
    int m_LeftFootNodeIndex = -1;
    int m_RightFootNodeIndex = -1;
    // 表示姿勢の両足の Z（モデル空間）。直前の Update と、その一つ前。差が足の前後の動き。
    float m_LeftFootZ = 0.0f;
    float m_RightFootZ = 0.0f;
    float m_PreviousLeftFootZ = 0.0f;
    float m_PreviousRightFootZ = 0.0f;
    const LucianAnimationDefinitionSet* m_AnimationDefinitions = nullptr;
    const PlaybackTable* m_Playbacks = nullptr;
    // 表示する姿勢を作る唯一の Animator。Actionの時間は持たない（Action時計が持つ）。
    Animator m_Animator;
    // 正式Action（m_AnimationState）の素材の再生位置。Actionの判定はすべてここを読む。Animator 内部と同じ時計の型。
    AnimationPlaybackClock m_ActionClock;
    // 勝利演出を再生している間だけ値を持つ（演出の再生速度）。nullopt は通常の再生。
    std::optional<float> m_PlayingVictorySpeed;
    // true の間、Animator は正式Actionとは別の素材（次の候補）か、正式Actionより先の位置を表示している。
    // false の間、Animator は正式Actionの素材をAction時計と同じ位置で再生している。
    bool m_IsEarlyDisplay = false;
    State m_DisplayAnimationState = State::Idle;
    // 先行表示を取り消して、表示を正式Actionの位置へ戻す混合をしているか。混合が終われば先行表示をやめる。
    bool m_IsDisplayAlignedToAction = false;
    std::vector<RootCurve> m_RootCurves;
#if defined(_DEBUG)
    // Action時計と Animator のずれを、素材を切り替えるまでに一度だけ報告したか。
    bool m_IsClockMismatchReported = false;
#endif
    // 前方ダッシュの終わり際に RunToStop を先行表示するときの、Hips の水平の固定位置（モデル空間）。
    // 先行表示の間 Actor はダッシュの速度で動いているため、素材の腰の前進を表示に出すと二重に進む。
    // 先行表示を始めた瞬間の腰の位置に固定し、正式な RunToStop の間もこの表示を使い続けて位置を飛ばさない。
    std::optional<DirectX::SimpleMath::Vector3> m_EarlyStopRootAnchor;
    FootIK m_FootIK;
    FootIK::DebugLegs m_FootIKDebugLegs{};
    State m_AnimationState = State::Idle;
    // ===== Root Motion（RunTurn180・RunToStop）=====
    // 素材の Hips の動きを毎フレーム差分にして Actor へ渡し、姿勢の Hips は固定位置へ戻す（二重に動かさない）。
    int m_RootMotionNodeIndex = -1;
    // 素材の再生を始めた最初の Update で固定位置と前回値を取ったか。素材を切り替えると false に戻る。
    bool m_IsRootMotionInitialized = false;
    float m_RootMotionDelaySeconds = 0.0f;
    // Root Motion を引く素材の位置（0～1、停止位置を越えて数える）。停止位置で止まる Action時計とは別に進める。
    float m_RootMotionClipRatio = 0.0f;
    // 素材の開始時の Hips の位置（モデル空間）。姿勢の Hips の水平位置をここへ固定する。
    DirectX::SimpleMath::Vector3 m_RootMotionAnchor = DirectX::SimpleMath::Vector3::Zero;
    // 前回の Update での Hips の位置と向き。今回との差が m_RootMotionDelta になる。
    DirectX::SimpleMath::Vector3 m_PreviousRootPosition = DirectX::SimpleMath::Vector3::Zero;
    float m_PreviousRootYaw = 0.0f;
    // 素材の開始から Actor へ渡した旋回の合計。姿勢からこの分を戻し、体が二重に回らないようにする。
    float m_RootYaw = 0.0f;
    // 今回の Update で生じた差分。Action が ConsumeRootMotionDelta で一度だけ受け取る。
    RootMotionDelta m_RootMotionDelta{};
    // RunToStop の出だしの速さ（モデル空間、再生速度 1）。ダッシュをこの速さまで減速して受け渡す。
    float m_RunToStopStartSpeed = 0.0f;
};
