#include "LucianActionController.h"

#include <algorithm>
#include <cmath>
#include "LucianCharacter.h"

using State = LucianActionController::State;
using Animation = LucianAnimationState;
using Mode = LucianCharacter::Mode;
using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

// 連段 C と重攻撃で共用する、刀の準備と入力方向への旋回。
void LucianActionController::EnterSwordAttack(const DirectX::SimpleMath::Vector3& direction)
{
    using namespace DirectX::SimpleMath;
    const bool isDirectionPresent = direction.LengthSquared() > 1.0e-6f;
    m_AttackMoveDirection = (isDirectionPresent) ? direction :
        Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(m_ActionStartYaw));
    m_Character.SetMode(LucianCharacter::Mode::Combat);
    m_Character.m_Sword.Attack();
    if (isDirectionPresent)
    {
        m_AttackTurnStartYaw = m_Character.GetTransform().GetRotation().y;
        m_AttackTurnTargetYaw = m_AttackTurnStartYaw + std::remainder(
            std::atan2(-direction.x, -direction.z) - m_AttackTurnStartYaw,
            DirectX::XM_2PI);
        m_AttackTurnProgress = 0.0f;
    }
}

// ===== 攻撃の前進・接続時の転向 =====
Vector3 LucianActionController::UpdateAttackVelocity(float speed, float deltaTime)
{
    if ((m_State == State::AttackB || m_State == State::AttackC || IsHeavyAttack(m_State)) && m_AttackTurnProgress < 1.0f)
    {
        const LucianActionSettings* settings = GetCurrentAttackSettings();
        if (!settings) return Vector3::Zero;
        const float seconds = settings->TurnSeconds;
        m_AttackTurnProgress = (seconds > 0.0f) ? std::min(m_AttackTurnProgress + deltaTime / seconds, 1.0f) : 1.0f;
        Vector3 rotation = m_Character.GetTransform().GetRotation();
        rotation.y = m_AttackTurnStartYaw + (m_AttackTurnTargetYaw - m_AttackTurnStartYaw) * m_AttackTurnProgress;
        m_Character.GetTransform().SetRotation(rotation);
    }
    // 壁に阻まれた距離は持ち越さず、この区間の速度だけを返す。
    return m_AttackMoveDirection * speed;
}
