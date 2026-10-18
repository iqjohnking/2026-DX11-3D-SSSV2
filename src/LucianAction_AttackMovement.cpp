#include "LucianActionController.h"

#include <algorithm>
#include <cmath>
#include "LucianCharacter.h"

using State = LucianActionController::State;
using Animation = LucianAnimationState;
using Mode = LucianCharacter::Mode;
using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

// ===== 攻撃 A/B/C: 入力方向の固定・前進・接続時の転向 =====
Vector3 LucianActionController::UpdateAttackVelocity(float speed, float deltaTime)
{
    if ((m_State == State::AttackB || m_State == State::AttackC) && m_AttackTurnProgress < 1.0f)
    {
        const float seconds = GetCurrentAttackSettings()->TurnSeconds;
        m_AttackTurnProgress = (seconds > 0.0f) ? std::min(m_AttackTurnProgress + deltaTime / seconds, 1.0f) : 1.0f;
        Vector3 rotation = m_Character.GetTransform().GetRotation();
        rotation.y = m_AttackTurnStartYaw + (m_AttackTurnTargetYaw - m_AttackTurnStartYaw) * m_AttackTurnProgress;
        m_Character.GetTransform().SetRotation(rotation);
    }
    // 壁に阻まれた距離は持ち越さず、この区間の速度だけを返す。
    return m_AttackMoveDirection * speed;
}
