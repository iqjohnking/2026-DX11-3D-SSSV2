#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>

#include "Object/Character/Lucian/LucianCharacter.h"

using ActionState = LucianActionController::ActionState;
using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

// 複数の攻撃動作が共用する仕組み（刀の準備、前進と転向、回転）。
// いつ始めていつ終えるか、次に何へ接続するかは各動作の LucianAction_*.cpp が決める。

// 全攻撃で共用する、刀の準備と入力方向への旋回。
// 方向が 0（A と空中攻撃は常に 0 を渡す）なら振り向かず、開始時の Actor 正面へ前進する。
void LucianActionController::EnterSwordAttack(const Vector3& direction)
{
    const bool isDirectionPresent = IsDirectionPresent(direction);
    m_AttackMoveDirection = (isDirectionPresent) ? direction :
        Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(m_ActionStartYaw));
    m_Character.SetMode(LucianCharacter::Mode::Combat);
    m_Character.m_Sword.Attack();
    // 接続入力の方向へ、TurnSeconds を使って旋回する。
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
    if ((m_State == ActionState::AttackB || m_State == ActionState::AttackC || IsHeavyAttack(m_State)) && m_AttackTurnProgress < 1.0f)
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

// ===== 回転（空中攻撃と回転派生で共用） =====

// 開始時の向きから、段階の長さで SpinTurns 回だけ水平に回す。整数回なら回り終えたときに元の向きへ戻る。
void LucianActionController::ApplySpinRotation()
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase || phase->DurationSeconds <= 0.0f) return;
    const float progress = std::clamp(m_PhaseElapsedSeconds / phase->DurationSeconds, 0.0f, 1.0f);
    Vector3 rotation = m_Character.GetTransform().GetRotation();
    rotation.y = m_ActionStartYaw + DirectX::XM_2PI * phase->SpinTurns * progress;
    m_Character.GetTransform().SetRotation(rotation);
}

// 回転を終えたときの向き。moveDirection（ワールド座標）があればその方向、なければ開始時の向きへ揃え、
// 回転途中の角度を残さない。
void LucianActionController::FaceSpinExit(const Vector3& moveDirection)
{
    Vector3 rotation = m_Character.GetTransform().GetRotation();
    rotation.y = IsDirectionPresent(moveDirection) ? std::atan2(-moveDirection.x, -moveDirection.z) : m_ActionStartYaw;
    m_Character.GetTransform().SetRotation(rotation);
}

// 空中攻撃は回転前の向き、回転派生は直進する方向（回り終えたときに向く方向）。それ以外は現在の向き。
float LucianActionController::GetFollowYaw() const
{
    if (m_State == ActionState::SpinAttack && IsDirectionPresent(m_AttackMoveDirection))
    {
        return std::atan2(-m_AttackMoveDirection.x, -m_AttackMoveDirection.z);
    }
    if (m_State == ActionState::AirAttack || m_State == ActionState::SpinAttack)
    {
        return m_ActionStartYaw;
    }
    return m_Character.GetTransform().GetRotation().y;
}

// 攻撃の前進窓の中で、指定した再生位置までに進む距離。
float LucianActionController::AttackDistanceAt(float normalizedTime, const LucianActionPhaseSettings& settings)
{
    const float progress = std::clamp(
        (normalizedTime - settings.MoveStartNormalizedTime) /
        (settings.MoveEndNormalizedTime - settings.MoveStartNormalizedTime),
        0.0f,
        1.0f);
    return settings.ForwardDistance * progress;
}
