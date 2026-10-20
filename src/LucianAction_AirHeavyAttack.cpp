#include "LucianActionController.h"

#include "LucianCharacter.h"

#include <algorithm>

LucianActionController::Result LucianActionController::TryStartAirHeavyAttack(
    const DirectX::SimpleMath::Vector3& direction)
{
    if (m_PendingAction || IsExclusive(m_State) || m_Character.GetMovement().IsGrounded())
        return Result::Rejected;

    if (!m_Character.m_Animation.PlayStateImmediately(LucianAnimationState::AirHeavyAttack))
        return Result::Rejected;
    StartActionExecution(State::AirHeavyAttack, direction);
    m_AirHeavyAttackAirborneSeconds = 0.0f;
    return Result::Started;
}

void LucianActionController::ApplyAirHeavyAttackMovement(const StageCollisionData& collision, float deltaTime)
{
    const LucianAirHeavyAttackSettings& settings = m_Character.m_ActionSettings.AirHeavyAttack;
    const bool grounded = m_Character.GetMovement().IsGrounded();
    const bool readyToFall = m_AirHeavyAttackAirborneSeconds >= settings.RiseSeconds + settings.HoverSeconds &&
        m_Character.m_Animation.IsAtHoldTime();
    float verticalVelocity = 0.0f;
    if (grounded || readyToFall)
        verticalVelocity = -settings.FallSpeed;
    else if (deltaTime > 0.0f && settings.RiseSeconds > 0.0f)
    {
        // 高さの差分を速度にする。上昇の始点・終点を滑らかにし、幀時間による高さの差を抑える。
        const auto riseHeightAt = [&settings](float seconds)
        {
            const float progress = std::clamp(seconds / settings.RiseSeconds, 0.0f, 1.0f);
            return settings.RiseHeight * progress * progress * (3.0f - 2.0f * progress);
        };
        verticalVelocity = (riseHeightAt(m_AirHeavyAttackAirborneSeconds + deltaTime) -
            riseHeightAt(m_AirHeavyAttackAirborneSeconds)) / deltaTime;
    }
    if (!grounded) m_AirHeavyAttackAirborneSeconds += deltaTime;
    m_Character.GetMovement().Update(
        m_Character.GetTransform(), collision, DirectX::SimpleMath::Vector3::Zero, false, deltaTime,
        std::nullopt, true, false, verticalVelocity);
    if (m_Character.GetMovement().IsGrounded()) m_HasUsedDoubleJump = false;
}

void LucianActionController::MaintainAirHeavyAttackHitbox()
{
    // 再生位置の制限は再生側で行い、動作側は着地まで判定を維持する。
    if (!m_Character.GetMovement().IsGrounded() && m_Character.m_Animation.IsAtHoldTime())
    {
        const LucianActionSettings* settings = GetCurrentAttackSettings();
        if (!settings) return;
        m_Character.m_Sword.EnableAttackHitbox(settings->AttackHitboxCenter, settings->AttackHitboxRadius);
    }
}

void LucianActionController::UpdateAirHeavyAttack(float deltaTime)
{
    const CharacterMovementComponent& movement = m_Character.GetMovement();
    if (!movement.IsGrounded())
    {
        m_ActionElapsedSeconds = 0.0f;
        return;
    }
    // 着地した瞬間に判定を消し、同じ姿勢を実時間で保持する。
    m_Character.m_Sword.DisableAttackHitbox();
    if (Collider* attack = m_Character.FindCollider(m_Character.m_SwordColliderId)) attack->Enabled = false;
    if (movement.DidLandThisFrame())
    {
        m_ActionElapsedSeconds = 0.0f;
        return;
    }
    m_ActionElapsedSeconds += deltaTime;
    const LucianAirHeavyAttackSettings& settings = m_Character.m_ActionSettings.AirHeavyAttack;
    if (m_ActionElapsedSeconds < settings.LandingHoldSeconds) return;
    LucianAnimationController& animation = m_Character.m_Animation;
    AnimationTransitionSettings transition = animation.GetTransitionSettings(
        animation.GetState(), LucianAnimationState::CombatIdle);
    // 動作側の着地待機は完了済み。停止中の素材に Exit Time を待たせない。
    transition.StartMode = AnimationTransitionStartMode::Immediate;
    transition.BlendSeconds = m_Character.m_AnimationDefinitions.AirHeavyAttack.BlendSeconds;
    transition.PreserveCurrentPose = true;
    if (animation.TransitionTo(LucianAnimationState::CombatIdle, transition))
    {
        FinishAction();
        m_State = State::CombatIdle;
    }
}

void LucianActionController::HandleAirHeavyAttackEvent(const AnimationPlaybackEvent& event)
{
    // 着地後は判定を再開しない。振り下ろし後の終了イベントも落下中は使わない。
    if (m_Character.GetMovement().IsGrounded()) return;
    if (m_Character.m_Animation.IsAtHoldTime())
        return;
    const LucianActionSettings* settings = GetCurrentAttackSettings();
    if (!settings) return;
    HandleSwordAttackEvent(event, *settings);
}
