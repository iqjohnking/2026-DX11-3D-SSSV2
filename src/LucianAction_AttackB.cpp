#include "LucianActionController.h"

#include "LucianCharacter.h"

#include <cmath>

bool LucianActionController::CanStartAttackB() const
{
    return m_State == State::AttackARecovery || (m_State == State::AttackA && IsAttackComboReady());
}

void LucianActionController::EnterAttackB(const DirectX::SimpleMath::Vector3& direction)
{
    using namespace DirectX::SimpleMath;
    const bool hasDirection = direction.LengthSquared() > 1.0e-6f;
    m_AttackMoveDirection = hasDirection ? direction :
        Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(m_ActionStartYaw));
    m_Character.SetMode(LucianCharacter::Mode::Combat);
    m_Character.m_Sword.Attack();
    // B からは接続入力の方向へ、TurnSeconds を使って旋回する。
    if (hasDirection)
    {
        m_AttackTurnStartYaw = m_Character.GetTransform().GetRotation().y;
        m_AttackTurnTargetYaw = m_AttackTurnStartYaw + std::remainder(
            std::atan2(-direction.x, -direction.z) - m_AttackTurnStartYaw,
            DirectX::XM_2PI);
        m_AttackTurnProgress = 0.0f;
    }
}

// B 本体: C 接続は B の ComboGate を使う。入力なしなら B 収刀へ進む。
void LucianActionController::UpdateAttackB()
{
    if (m_Character.m_Animation.HasFinished())
        BeginAction(State::AttackBRecovery, DirectX::SimpleMath::Vector3::Zero, false);
}

void LucianActionController::UpdateAttackBRecovery(const Input& input)
{
    const bool finished = GetActionElapsedSeconds() >= GetActionDurationSeconds();
    const bool moveCancel = !IsMovementLocked() && input.Direction.LengthSquared() > 1.0e-6f;
    if (finished || moveCancel)
        FinishAction();
}

void LucianActionController::HandleAttackBEvent(const AnimationPlaybackEvent& event)
{
    HandleSwordAttackEvent(event, m_Character.m_ActionSettings.AttackB);
}
