/// @file
/// @brief 空中ジャスト回避の反撃。敵を少し引き寄せてから連続で斬る。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

using DirectX::SimpleMath::Vector3;

// ===== 開始 =====

bool LucianActionController::BeginAirJustEvadeAttack()
{
    if (!BeginActionAnimation(ActionState::AirJustEvadeAttack)) return false;

    StopSlowMotion();
    InitializeActionState(ActionState::AirJustEvadeAttack);
    FaceJustEvadeTarget();
    ResetForActionStart();
    m_HasRunIntent = false;
    m_HasStartedAirCounterSlashes = false;
    EnterSwordAttack(Vector3::Zero);

    // 範囲内の敵を引き寄せる判定を、このフレームだけ出す。引き寄せは命中した Lucian が行う。
    m_Character.m_AttackColliders.BeginPull();
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム =====

void LucianActionController::UpdateAirJustEvadeAttack(const Input&)
{
    if (IsPhaseFinished())
    {
        FinishAction();
        return;
    }

    const float elapsed = GetCurrentPhaseElapsedSeconds();
    if (!m_HasStartedAirCounterSlashes && elapsed >= m_Character.m_ActionSettings.AirCounterPull.Seconds)
    {
        m_HasStartedAirCounterSlashes = true;
        const float remainingSeconds = GetCurrentPhaseDurationSeconds() - elapsed;
        m_Character.m_PhantomSwords.Begin(remainingSeconds, true, m_Character.m_Sword);
    }
}

void LucianActionController::MoveAirJustEvadeAttack(MoveStep& step)
{
    CharacterMovementComponent::MoveRequest request;
    request.VerticalVelocity = 0.0f;
    m_Character.GetMovement().Update(m_Character, step.StageCollision, request, step.DeltaTime);
}
