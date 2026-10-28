#include "LucianActionController.h"

#include "LucianCharacter.h"

bool LucianActionController::IsAttackAAllowed() const
{
    return m_State == State::Locomotion || m_State == State::CombatIdle || m_State == State::Landing;
}

void LucianActionController::EnterAttackA()
{
    // A は入力方向へ振り向かず、開始時の Actor 正面へ前進する。
    m_AttackMoveDirection = DirectX::SimpleMath::Vector3::TransformNormal(
        DirectX::SimpleMath::Vector3::Forward,
        DirectX::SimpleMath::Matrix::CreateRotationY(m_ActionStartYaw));
    m_Character.SetMode(LucianCharacter::Mode::Combat);
    m_Character.m_Sword.Attack();
}

// A の揮刀: 先行閃避・B 接続を共通入口で処理した後、入力なしなら同じ動作の収刀段階へ進む。
void LucianActionController::UpdateAttackA()
{
    if (IsPhaseFinished())
    {
        EnterRecoveryPhase();
    }
}

// A の収刀段階: 閃避とジャンプは全区間、通常移動だけ末尾で許可する。
void LucianActionController::UpdateAttackARecovery(const Input& input)
{
    const bool isFinished = GetActionElapsedSeconds() >= GetActionDurationSeconds();
    const bool isMoveCancel = !IsMovementLocked() && input.Direction.LengthSquared() > 1.0e-6f;
    if (isFinished || isMoveCancel)
    {
        FinishAction();
    }
}
