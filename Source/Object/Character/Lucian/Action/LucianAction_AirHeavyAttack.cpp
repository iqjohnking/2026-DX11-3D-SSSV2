#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>

#include "Object/Character/Lucian/LucianCharacter.h"

// 開始：表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginAirHeavyAttack(const DirectX::SimpleMath::Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::AirHeavyAttack)) return false;

    InitializeActionState(ActionState::AirHeavyAttack);
    m_CanContinueDashAsRun = false;
    m_HasRunIntent = false;
    ResetForActionStart();
    EnterSwordAttack(direction);
    BeginActionEvents(true);
    return true;
}

void LucianActionController::ApplyAirHeavyAttackMovement(const StageCollisionData& stageCollision, float deltaTime)
{
    // 空中版には地上攻撃の水平前進やレール補正を適用せず、旋回だけを進める。
    UpdateAttackTurnAndVelocity(0.0f, deltaTime);
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase) return;

    float verticalVelocity = 0.0f;
    if (m_ActionPhase == LucianPhase::Fall || m_ActionPhase == LucianPhase::Landing)
    {
        verticalVelocity = -phase->FallSpeed;
    }
    else if (m_ActionPhase == LucianPhase::Rise && deltaTime > 0.0f && phase->DurationSeconds > 0.0f)
    {
        // 設定時間（ゲーム時間）内に上昇距離を配分し、前回からの差分を速度にする。
        const auto heightAt = [phase](float seconds)
        {
            const float t = std::clamp(seconds / phase->DurationSeconds, 0.0f, 1.0f);
            return phase->RiseHeight * t * t * (3.0f - 2.0f * t);
        };
        verticalVelocity = (heightAt(m_PhaseElapsedSeconds) - heightAt(m_PreviousPhaseSeconds)) / deltaTime;
    }
    m_Character.GetMovement().Update(m_Character.GetTransform(), stageCollision, DirectX::SimpleMath::Vector3::Zero,
        false, deltaTime, std::nullopt, true, false, verticalVelocity);
}

void LucianActionController::UpdateAirHeavyAttack()
{
    // 接地は時刻に優先する。上昇中に地面へ当たった場合も判定を閉じる。
    if (m_Character.GetMovement().IsGrounded() && m_ActionPhase != LucianPhase::Landing)
    {
        EnterPhase(3);
        return;
    }
    if (!IsPhaseFinished()) return;

    if (m_ActionPhase == LucianPhase::Rise)
    {
        EnterPhase(1);
        if (IsPhaseFinished())
        {
            EnterPhase(2);
        }
    }
    else if (m_ActionPhase == LucianPhase::Hover)
    {
        EnterPhase(2);
    }
    else if (m_ActionPhase == LucianPhase::Landing)
    {
        // 混合方法は AirHeavyAttack → CombatIdle の遷移設定に従う。
        if (m_Character.m_AnimationController.TransitionTo(GetAirHeavyAttackExitAnimation()))
        {
            FinishAction();
            m_ActionState = ActionState::CombatIdle;
        }
    }
}

// 着地後の終了先は、移動入力に関係なく戦闘待機。正式な終了処理（UpdateAirHeavyAttack）と先行表示の両方がここを読む。
LucianAnimationState LucianActionController::GetAirHeavyAttackExitAnimation() const
{
    return LucianAnimationState::CombatIdle;
}

void LucianActionController::SelectAirHeavyAttackExitEarlyTransition(EarlyTransitionTarget& earlyTransitionTarget) const
{
    earlyTransitionTarget.Animation = GetAirHeavyAttackExitAnimation();
}
