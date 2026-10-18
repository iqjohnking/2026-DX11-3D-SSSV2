#include "LucianActionController.h"

#include "LucianCharacter.h"

#include <cmath>

bool LucianActionController::CanStartAttackC() const
{
    return m_State == State::AttackBRecovery || (m_State == State::AttackB && IsAttackComboReady());
}

void LucianActionController::EnterAttackC(const DirectX::SimpleMath::Vector3& direction)
{
    using namespace DirectX::SimpleMath;
    const bool hasDirection = direction.LengthSquared() > 1.0e-6f;
    m_AttackMoveDirection = hasDirection ? direction :
        Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(m_ActionStartYaw));
    m_Character.SetMode(LucianCharacter::Mode::Combat);
    m_Character.m_Sword.Attack();
    if (hasDirection)
    {
        m_AttackTurnStartYaw = m_Character.GetTransform().GetRotation().y;
        m_AttackTurnTargetYaw = m_AttackTurnStartYaw + std::remainder(
            std::atan2(-direction.x, -direction.z) - m_AttackTurnStartYaw,
            DirectX::XM_2PI);
        m_AttackTurnProgress = 0.0f;
    }
}

// C は連段先がない。設定時間とクリップ時間の短い方で通常状態へ戻る。
void LucianActionController::UpdateAttackC()
{
    if (GetActionElapsedSeconds() >= GetActionDurationSeconds())
        FinishAction();
}

void LucianActionController::HandleAttackCEvent(const AnimationPlaybackEvent& event)
{
    HandleSwordAttackEvent(event, m_Character.m_ActionSettings.AttackC);
}
