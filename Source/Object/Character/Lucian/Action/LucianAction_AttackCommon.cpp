/// @file
/// @brief 刀の準備、攻撃中の旋回と前進、回転後の向きを複数の攻撃で共用する。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>

#include "Object/Character/Lucian/LucianCharacter.h"

using ActionState = LucianActionController::ActionState;
using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

// 複数の攻撃Actionが共用する仕組み（刀の準備、前進と転向、回転）。
// いつ始めていつ終えるか、次に何へ接続するかは各Actionの LucianAction_*.cpp が決める。

// ===== 開始 =====

// 全攻撃で共用する、刀の準備と入力方向への旋回。
// 方向が 0 なら振り向かず、開始時の Actor 正面へ前進する。
void LucianActionController::EnterSwordAttack(const Vector3& direction)
{
    const bool hasDirection = HasDirection(direction);
    m_AttackMoveDirection = (hasDirection) ? direction :
        Vector3::TransformNormal(Vector3::Forward, Matrix::CreateRotationY(m_ActionStartYaw));
    m_Character.SetMode(LucianCharacter::Mode::Combat);
    // 接続入力の方向へ、TurnSeconds を使って旋回する。
    if (hasDirection)
    {
        m_AttackTurnStartYaw = m_Character.GetWorldRotation().y;
        m_AttackTurnTargetYaw = m_AttackTurnStartYaw + std::remainder(
            std::atan2(-direction.x, -direction.z) - m_AttackTurnStartYaw,
            DirectX::XM_2PI);
        m_AttackTurnProgress = 0.0f;
    }
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

// 地上攻撃の移動（連段・重攻撃）。揮刀中は接続時の旋回と再生位置からの前進、収刀中は止まる。
void LucianActionController::MoveSwordAttack(MoveStep& step)
{
    if (IsInNonRecoveryAttackPhase())
    {
        step.Velocity = UpdateAttackTurnAndVelocity(step.AttackMoveSpeed, step.DeltaTime);
        return;
    }
    m_PreviousMoveDirection = Vector3::Zero;
}

// ===== 細部 =====

// ----- 攻撃の前進・接続時の転向 -----
Vector3 LucianActionController::UpdateAttackTurnAndVelocity(float speed, float deltaTime)
{
    if ((m_ActionState == ActionState::AttackA || m_ActionState == ActionState::AttackB || m_ActionState == ActionState::AttackC || IsHeavyAttack(m_ActionState) ||
        m_ActionState == ActionState::LaunchAttack || m_ActionState == ActionState::SlamAttack || IsAirLightAttack(m_ActionState)) && m_AttackTurnProgress < 1.0f)
    {
        const LucianActionSettings* settings = GetAttackPhaseActionSettings();
        if (!settings) return Vector3::Zero;

        const float seconds = settings->TurnSeconds;
        m_AttackTurnProgress = (seconds > 0.0f) ? std::min(m_AttackTurnProgress + deltaTime / seconds, 1.0f) : 1.0f;
        Vector3 rotation = m_Character.GetWorldRotation();
        rotation.y = m_AttackTurnStartYaw + (m_AttackTurnTargetYaw - m_AttackTurnStartYaw) * m_AttackTurnProgress;
        m_Character.SetWorldRotation(rotation);
    }
    // 壁に阻まれた距離は持ち越さず、この区間の速度だけを返す。
    return m_AttackMoveDirection * speed;
}

// ===== 回転（回転派生・ジャスト回避で共用） =====

// 開始時の向きから、Phaseの長さで SpinTurns 回だけ水平に回す。整数回なら回り終えたときに元の向きへ戻る。
void LucianActionController::ApplySpinRotation(bool isEased)
{
    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase) return;

    const float durationSeconds = GetPhaseDurationSeconds(*phase);
    if (durationSeconds <= 0.0f) return;

    float spinProgress = std::clamp(GetCurrentPhaseElapsedSeconds() / durationSeconds, 0.0f, 1.0f);
    if (isEased)
    {
        // 回転の始めと終わりをゆっくりにし、中間で最も速くする。
        spinProgress = spinProgress * spinProgress * (3.0f - 2.0f * spinProgress);
    }
    Vector3 rotation = m_Character.GetWorldRotation();
    rotation.y = m_ActionStartYaw + DirectX::XM_2PI * phase->SpinTurns * spinProgress;
    m_Character.SetWorldRotation(rotation);
}

// 回転を終えたときの向き。moveDirection（ワールド座標）があればその方向、なければ開始時の向きへ揃え、
// 回転途中の角度を残さない。
void LucianActionController::FaceSpinExit(const Vector3& moveDirection)
{
    Vector3 rotation = m_Character.GetWorldRotation();
    rotation.y = HasDirection(moveDirection) ? std::atan2(-moveDirection.x, -moveDirection.z) : m_ActionStartYaw;
    m_Character.SetWorldRotation(rotation);
}

// 回転派生は直進する方向（回り終えたときに向く方向）。それ以外は現在の向き。
float LucianActionController::GetFollowYaw() const
{
    if (m_ActionState == ActionState::SpinAttack && HasDirection(m_AttackMoveDirection))
    {
        return std::atan2(-m_AttackMoveDirection.x, -m_AttackMoveDirection.z);
    }
    if (m_ActionState == ActionState::SpinAttack)
    {
        return m_ActionStartYaw;
    }
    return m_Character.GetWorldRotation().y;
}

// 攻撃の前進窓の中で、指定した再生位置までに進む距離。
float LucianActionController::GetAttackDistanceAt(float clipRatio, const LucianActionPhaseSettings& phase)
{
    const float moveRatio = std::clamp(
        (clipRatio - phase.MoveStartClipRatio) /
        (phase.MoveEndClipRatio - phase.MoveStartClipRatio),
        0.0f,
        1.0f);
    return phase.ForwardDistance * moveRatio;
}

// ダッシュ攻撃の、指定した再生位置までの前進距離。揮刀の素材全体（0.4 秒ほど）で m_DashAttackDistance 進む。
// 通常 A の前進窓（0.1～0.3、0.1 秒ほど）では距離 3～5 を全速で一気に走ってしまうため、窓は使わない。
// 速さは三次エルミート曲線：開始はダッシュの速さ（攻撃方向の成分、符号付き）、終わりは 0。
// 前方ダッシュはダッシュの速さのまま踏み込んで減速する。後方ダッシュは開始の速さが負（後ろへ動いている）なので、
// 少し後ろへ流れて止まり、踏み直して前へ加速し、また止まる（いきなり全速で前へ飛ばない）。
// 距離 = D × (h10(u)·a + h01(u))、u は 0～1、a = 開始の速さ × 素材秒 ÷ D（±3 に収め、行き過ぎて戻らない）。
float LucianActionController::GetDashAttackDistanceAt(float clipRatio, const LucianActionPhaseSettings& phase) const
{
    const float swingSeconds = m_Character.m_AnimationController.GetFullClipSeconds(phase.Animation);
    if (swingSeconds <= 0.0f) return m_DashAttackDistance;

    const float u = std::clamp(clipRatio, 0.0f, 1.0f);
    const float a = std::clamp(m_DashAttackStartSpeed * swingSeconds / m_DashAttackDistance, -3.0f, 3.0f);
    const float h10 = u * u * u - 2.0f * u * u + u;
    const float h01 = -2.0f * u * u * u + 3.0f * u * u;
    return m_DashAttackDistance * (h10 * a + h01);
}
