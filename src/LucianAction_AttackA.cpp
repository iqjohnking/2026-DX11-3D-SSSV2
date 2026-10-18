#include "LucianActionController.h"

#include "LucianCharacter.h"

bool LucianActionController::CanStartAttackA() const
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

// A 本体: 先行閃避・B 接続を共通入口で処理した後、入力なしなら収刀へ進む。
void LucianActionController::UpdateAttackA()
{
    if (m_Character.m_Animation.HasFinished())
        BeginAction(State::AttackARecovery, DirectX::SimpleMath::Vector3::Zero, false);
}

// A 収刀: B とジャンプは入力側。閃避・通常移動は末尾だけ許可する。
void LucianActionController::UpdateAttackARecovery(const Input& input)
{
    const bool finished = GetActionElapsedSeconds() >= GetActionDurationSeconds();
    const bool moveCancel = !IsMovementLocked() && input.Direction.LengthSquared() > 1.0e-6f;
    if (finished || moveCancel)
        FinishAction();
}

void LucianActionController::HandleAttackAEvent(const AnimationPlaybackEvent& event)
{
    HandleSwordAttackEvent(event, m_Character.m_ActionSettings.AttackA);
}
