/// @file
/// @brief 空中重攻撃の落下、接地時の処理と終了アニメーションへの遷移を扱う。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>

#include "Object/Character/Lucian/LucianCharacter.h"

// ===== 開始 =====

// 表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginAirHeavyAttack(const DirectX::SimpleMath::Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::AirHeavyAttack)) return false;

    InitializeActionState(ActionState::AirHeavyAttack);
    m_HasRunIntent = false;
    ResetForActionStart();
    EnterSwordAttack(direction);
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====
// Phase は接地で進むため Update を持たない。Phase の進行と終了は、移動の後の CheckGroundAirHeavyAttack が行う。

void LucianActionController::MoveAirHeavyAttack(MoveStep& step)
{
    // 空中版には地上攻撃の水平前進やレール補正を適用せず、旋回だけを進める。
    UpdateAttackTurnAndVelocity(0.0f, step.DeltaTime);
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase) return;

    float verticalVelocity = 0.0f;
    if (m_ActionPhase == LucianPhase::Fall || m_ActionPhase == LucianPhase::Landing)
    {
        verticalVelocity = -phase->FallSpeed;
    }
    else if (m_ActionPhase == LucianPhase::Rise && step.DeltaTime > 0.0f && phase->DurationSeconds > 0.0f)
    {
        // 設定時間（ゲーム時間）内に上昇距離を配分し、前回からの差分を速度にする。
        const auto heightAt = [phase](float seconds)
        {
            const float t = std::clamp(seconds / phase->DurationSeconds, 0.0f, 1.0f);
            return phase->RiseHeight * t * t * (3.0f - 2.0f * t);
        };
        verticalVelocity = (heightAt(m_PhaseElapsedSeconds) - heightAt(m_PreviousPhaseSeconds)) / step.DeltaTime;
    }
    CharacterMovementComponent::MoveRequest request;
    request.VerticalVelocity = verticalVelocity;
    m_Character.GetMovement().Update(m_Character, step.StageCollision, request, step.DeltaTime);
}

// 上昇 → 待機 → 落下 → 着地 と進め、着地を終えたら戦闘待機へ移る。終えた更新でも通常状態の選択はしないため、常に true。
bool LucianActionController::CheckGroundAirHeavyAttack(const MovementInput&)
{
    // 接地は時刻に優先する。上昇中に地面へ当たった場合も判定を閉じる。
    if (m_Character.GetMovement().IsGrounded() && m_ActionPhase != LucianPhase::Landing)
    {
        EnterPhase(3);
        return true;
    }
    if (!IsPhaseFinished()) return true;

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
    return true;
}

void LucianActionController::SelectAirHeavyAttackExitEarlyTransition(const Input&, EarlyTransitionTarget& earlyTransitionTarget) const
{
    earlyTransitionTarget.Animation = GetAirHeavyAttackExitAnimation();
}

// ===== 細部 =====

// 着地後の終了先は、移動入力に関係なく戦闘待機。正式な終了処理（CheckGroundAirHeavyAttack）と先行表示の両方がここを読む。
LucianAnimationState LucianActionController::GetAirHeavyAttackExitAnimation() const
{
    return LucianAnimationState::CombatIdle;
}
