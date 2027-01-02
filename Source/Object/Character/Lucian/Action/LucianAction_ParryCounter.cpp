/// @file
/// @brief ジャストパリィからの反撃。弾いた敵の手前まで一気に詰めて斬る。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <optional>

#include "Object/Character/Lucian/LucianCharacter.h"

using ActionState = LucianActionController::ActionState;
using Vector3 = DirectX::SimpleMath::Vector3;

// ===== 開始 =====

bool LucianActionController::BeginParryCounter()
{
    const CharacterBase* enemy = m_Character.FindJustEvadeTarget(m_ParriedEnemyId, LucianCharacter::EvadeTarget::Exact);
    if (!enemy) return false;

    const CharacterMovementComponent& movement = m_Character.GetMovement();
    const Vector3 position = m_Character.GetWorldPosition();
    Vector3 toEnemy = enemy->GetWorldPosition() - position;
    toEnemy.y = 0.0f;
    Vector3 direction = movement.ConstrainAreaDirection(toEnemy);
    if (!HasDirection(direction))
    {
        // 敵の真下・真上にいるときは、今の正面へ斬る。
        direction = Vector3::TransformNormal(Vector3::Forward,
            DirectX::SimpleMath::Matrix::CreateRotationY(m_Character.GetWorldRotation().y));
    }
    direction.Normalize();
    const float stopDistance = enemy->GetMovement().GetCapsule().Radius + m_Character.m_ActionSettings.ParryCounterDash.StopDistance;
    Vector3 displacement = direction * std::max(0.0f, toEnemy.Dot(direction) - stopDistance);
    if (const std::optional<Vector3> railPoint = movement.FindRailPathPoint(position + displacement))
    {
        displacement = *railPoint - position;
        displacement.y = 0.0f;
    }
    if (!BeginActionAnimation(ActionState::ParryCounter)) return false;

    InitializeActionState(ActionState::ParryCounter);
    FaceSpinExit(direction);
    ResetForActionStart();
    m_HasRunIntent = false;
    m_ParryCounterDisplacement = displacement;
    EnterSwordAttack(direction);
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

// 詰め終えたら斬り、斬り終えたら通常状態へ戻す。
void LucianActionController::UpdateParryCounter(const Input&)
{
    if (!IsPhaseFinished()) return;

    if (m_ActionPhase == LucianPhase::Charge)
    {
        EnterPhase(1);
        return;
    }
    FinishAction();
}

void LucianActionController::MoveParryCounter(MoveStep& step)
{
    if (m_ActionPhase != LucianPhase::Charge)
    {
        MoveSwordAttack(step);
        return;
    }
    // この更新で進んだ時間の割合だけ動かし、フレーム数によらず同じ距離を詰める。
    const float duration = GetCurrentPhaseDurationSeconds();
    if (duration <= 0.0f || step.DeltaTime <= 0.0f) return;

    const float progress = std::min(m_PhaseElapsedSeconds, duration) - std::min(m_PreviousPhaseSeconds, duration);
    step.Velocity = m_ParryCounterDisplacement * (progress / duration / step.DeltaTime);
}
