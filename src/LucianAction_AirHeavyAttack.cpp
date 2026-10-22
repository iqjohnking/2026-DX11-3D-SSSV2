#include "LucianActionController.h"

#include <algorithm>
#include "LucianCharacter.h"

bool LucianActionController::CanStartAirHeavyAttack() const
{
    return !IsExclusive(m_State) && !m_Character.GetMovement().IsGrounded();
}

void LucianActionController::ApplyAirHeavyAttackMovement(const StageCollisionData& collision, float deltaTime)
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase) return;
    float verticalVelocity = 0.0f;
    if (m_Phase == LucianPhase::Fall || m_Phase == LucianPhase::Landing)
        verticalVelocity = -phase->FallSpeed * phase->Playback.PlaybackSpeed;
    else if (m_Phase == LucianPhase::Rise && deltaTime > 0.0f && phase->DurationSeconds > 0.0f)
    {
        // 設定時間の差分から速度を求める。倍率を変えても上昇距離は変わらない。
        const auto heightAt = [phase](float seconds)
        {
            const float t = std::clamp(seconds / phase->DurationSeconds, 0.0f, 1.0f);
            return phase->RiseHeight * t * t * (3.0f - 2.0f * t);
        };
        verticalVelocity = (heightAt(m_PhaseElapsedSeconds) - heightAt(m_PreviousPhaseSeconds)) / deltaTime;
    }
    m_Character.GetMovement().Update(m_Character.GetTransform(), collision, DirectX::SimpleMath::Vector3::Zero,
        false, deltaTime, std::nullopt, true, false, verticalVelocity);
    if (m_Character.GetMovement().IsGrounded()) m_HasUsedDoubleJump = false;
}

// 着地後は移動入力に関係なく戦闘待機へ移る。先行表示もこの終了先を使う。
LucianAnimationState LucianActionController::GetAirHeavyAttackExitAnimation() const
{
    return LucianAnimationState::CombatIdle;
}

void LucianActionController::UpdateAirHeavyAttack(float deltaTime)
{
    (void)deltaTime;
    // 接地は時刻に優先する。上昇中に地面へ当たった場合も判定を閉じる。
    if (m_Character.GetMovement().IsGrounded() && m_Phase != LucianPhase::Landing)
    {
        EnterPhase(3);
        return;
    }
    if (!IsPhaseFinished()) return;
    if (m_Phase == LucianPhase::Rise)
    {
        EnterPhase(1);
        if (IsPhaseFinished()) EnterPhase(2);
    }
    else if (m_Phase == LucianPhase::Hover) EnterPhase(2);
    else if (m_Phase == LucianPhase::Landing)
    {
        // 混合方法は AirHeavyAttack → 終了先の転場設定に従う。着地で動作が終わるため、開始は待たない。
        LucianAnimationController& animation = m_Character.m_Animation;
        const LucianAnimationState exit = GetAirHeavyAttackExitAnimation();
        AnimationTransitionSettings transition = animation.GetTransitionSettings(animation.GetState(), exit);
        transition.StartMode = AnimationTransitionStartMode::Immediate;
        if (animation.TransitionTo(exit, transition))
        {
            FinishAction();
            m_State = State::CombatIdle;
        }
    }
}
