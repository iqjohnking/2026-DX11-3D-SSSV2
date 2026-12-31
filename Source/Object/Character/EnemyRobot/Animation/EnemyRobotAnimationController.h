#pragma once

#include "Graphics/Animation/Animator.h"
#include "Object/Character/EnemyRobot/Animation/EnemyRobotAnimationDefinition.h"

/// 素材と再生状態だけを持つ。追跡・移動・削除の判断は行動側に置く。
class EnemyRobotAnimationController final
{
public:
    using State = EnemyRobotAnimationState;
    /// skeleton は所有者の共有モデルが保持し、このコントローラーより長く生存する。
    bool Initialize(const std::string& modelPath, const Skeleton& skeleton, const EnemyRobotAnimationDefinitionSet& settings,
        bool hasElectricDischarge, bool hasJumpKick, std::string& error);
    void Update(float deltaTime) { m_Animator.Update(deltaTime); }
    void TransitionTo(State state, bool isRestart = false);
    State GetState() const { return m_State; }
    /// 状態の素材を読んであるか。放電と跳び蹴りは持たない型がある。
    bool HasClip(State state) const { return FindClip(state) != nullptr; }
    AnimationPlaybackId GetPlaybackId() const { return m_Animator.GetPlaybackId(); }
    std::span<const AnimationPlaybackEvent> GetTriggeredEvents() const { return m_Animator.GetTriggeredEvents(); }
    float GetNormalizedTime() const { return m_Animator.GetNormalizedTime(); }
    const std::vector<DirectX::SimpleMath::Matrix>& GetBoneMatrices() const { return m_Animator.GetBoneMatrices(); }
    /// 状態の素材を先頭から再生したとき、指定イベントに届くまでの秒数。見つからなければ 0。
    float GetEventSeconds(State state, std::string_view name) const;

private:
    std::shared_ptr<const AnimationClip> FindClip(State state) const;
    std::shared_ptr<const AnimationClip> m_IdleClip;
    std::shared_ptr<const AnimationClip> m_WalkClip;
    std::shared_ptr<const AnimationClip> m_WalkBackClip;
    std::shared_ptr<const AnimationClip> m_RunClip;
    std::shared_ptr<const AnimationClip> m_ShootClip;
    std::shared_ptr<const AnimationClip> m_ElectricDischargeClip;
    std::shared_ptr<const AnimationClip> m_JumpKickClip;
    std::shared_ptr<const AnimationClip> m_JumpKickLandClip;
    std::shared_ptr<const AnimationClip> m_DamageClip;
    std::shared_ptr<const AnimationClip> m_DeathClip;
    EnemyRobotAnimationDefinitionSet m_Definitions;
    Animator m_Animator;
    State m_State = State::Idle;
};
