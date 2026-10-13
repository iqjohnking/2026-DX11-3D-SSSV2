#pragma once

#include <array>
#include <span>
#include <string>
#include "Animator.h"
#include "FootIK.h"
#include "LucianActionSettings.h"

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
    // actions は所有者が保持し、このコントローラーより長く生存する。
    bool Initialize(const std::string& modelPath, const Skeleton& skeleton, const LucianActions& actions, std::string& error);
    void RefreshPlaybackSettings();
    void Update(float deltaTime);
    // RunTurn180 の水平移動・旋回を一度だけ消費する。イベント走査は予約口。
    RootMotionDelta ConsumeRootMotionDelta();
    void RebaseBlendSource(const DirectX::SimpleMath::Matrix& modelTransform);
    void ApplyFootIK(bool isGrounded, const Transform& transform, const StageCollisionData& stageCollision);
    std::span<const AnimationEvent> GetTriggeredEvents() const;
    // 同じ状態への要求では再生を巻き戻さない。再開には PlayStateImmediately を使う。
    bool TransitionTo(State state);
    bool TransitionTo(State state, float blendSeconds);
    bool PlayStateImmediately(State state);
    bool HasState(State state) const;
    std::shared_ptr<const AnimationClip> GetClip(State state) const;
    static const char* GetStateName(State state);
    bool GetLooping(State state) const;
    float GetPlaybackSpeed(State state) const;
    float GetDurationSeconds(State state) const;
    // 混合中は切り替え先の状態と再生進捗を返す。
    State GetState() const { return m_State; }
    float GetNormalizedTime() const { return m_Animator.GetNormalizedTime(); }
    bool IsTransitioning() const { return m_Animator.IsBlending(); }
    float GetTransitionProgress() const { return m_Animator.GetBlendProgress(); }
    bool HasFinished() const { return m_Animator.IsPlaybackFinished(); }
    const std::vector<DirectX::SimpleMath::Matrix>& GetBoneMatrices() const { return m_Animator.GetBoneMatrices(); }
    DirectX::SimpleMath::Matrix GetNodeModelMatrix(int nodeIndex) const
    { return m_Animator.GetNodeModelMatrix(nodeIndex); }
private:
    void ResetRootMotion();
    std::array<std::shared_ptr<const AnimationClip>, kStateCount> m_Clips;
    const LucianActions* m_Actions = nullptr;
    Animator m_Animator;
    FootIK m_FootIK;
    State m_State = State::Idle;
    int m_RootMotionNodeIndex = -1;
    bool m_RootMotionInitialized = false;
    DirectX::SimpleMath::Vector3 m_RootMotionAnchor = DirectX::SimpleMath::Vector3::Zero;
    DirectX::SimpleMath::Vector3 m_PreviousRootPosition = DirectX::SimpleMath::Vector3::Zero;
    float m_PreviousRootYaw = 0.0f;
    float m_RootYaw = 0.0f;
    RootMotionDelta m_RootMotionDelta{};
};
