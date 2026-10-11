#pragma once

#include <array>
#include <string>
#include "Animator.h"

// Lucian の素材一覧と再生設定を持つ。行動の可否や入力はキャラクター側が判断する。
class LucianAnimationController final
{
public:
    enum class State : std::size_t
    {
        Idle, CombatIdle, Walk, Jog, Run, RunTurn180, DashForward, DashBackward,
        AttackA, AttackARecovery, AttackB, AttackBRecovery, AttackC, JumpStart, AirIdle, Land,
        Count,
    };
    static constexpr std::size_t kStateCount = static_cast<std::size_t>(State::Count);
    static constexpr float kDefaultBlendSeconds = 0.15f;

    // skeleton は共有モデルが所有し、このコントローラーより長く生存する。
    bool Initialize(const std::string& modelPath, const Skeleton& skeleton, std::string& error);
    void Update(float deltaTime);
    // 同じ状態への要求では再生を巻き戻さない。再開には PlayStateImmediately を使う。
    bool TransitionTo(State state, float blendSeconds = kDefaultBlendSeconds);
    bool PlayStateImmediately(State state);
    bool HasState(State state) const;
    std::shared_ptr<const AnimationClip> GetClip(State state) const;
    static const char* GetStateName(State state);
    static bool GetLooping(State state);
    static float GetPlaybackSpeed(State state);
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
    std::array<std::shared_ptr<const AnimationClip>, kStateCount> m_Clips;
    Animator m_Animator;
    State m_State = State::Idle;
};
