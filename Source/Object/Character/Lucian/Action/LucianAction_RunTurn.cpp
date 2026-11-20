#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

bool LucianActionController::BeginRunTurn()
{
    if (!BeginActionAnimation(ActionState::RunTurn180)) return false;

    InitializeActionState(ActionState::RunTurn180);
    m_CanContinueDashAsRun = false;
    m_HasRunIntent = m_HasMoveInput && !m_IsWalkRequested;
    ResetForActionStart();
    BeginActionEvents(true);
    return true;
}

bool LucianActionController::CanStartRunTurn(const Vector3& direction) const
{
    Vector3 horizontal = direction;
    horizontal.y = 0.0f;
    if (m_IsWalkRequested || m_RunDirectionMemorySeconds <= 0.0f || !HasDirection(horizontal)) return false;

    horizontal.Normalize();
    return m_PreviousRunDirection.Dot(horizontal) <= m_Character.m_ActionSettings.RunTurn180.DirectionDot;
}

// ===== 走行転向・止まる演出: 開始時の座標系で Root Motion を一度だけ適用する =====
Vector3 LucianActionController::UpdateRootMotionRotationAndVelocity(const Vector3& translation, float yaw, float deltaTime)
{
    Transform& transform = m_Character.GetTransform();
    Vector3 rotation = transform.GetRotation();
    rotation.y += yaw;
    transform.SetRotation(rotation);
    // 平行移動だけをワールド速度にする。向きは元の Root Motion の角度で更新する。
    if (deltaTime <= 0.0f) return Vector3::Zero;

    return Vector3::TransformNormal(
        translation,
        Matrix::CreateScale(transform.GetScale()) * Matrix::CreateRotationY(m_ActionStartYaw)) / deltaTime;
}

void LucianActionController::UpdateRunTurn()
{
    if (IsPhaseFinished())
    {
        FinishAction();
    }
}

// 移動前の座標系から、移動後の座標系へ混合元を補正する。
// 呼び出しは通常状態の選択後。同じ更新で転向が終わった場合も、前の姿勢を保つ。
void LucianActionController::RebaseRunTurnBlend(const Matrix& worldBeforeMovement)
{
    const Matrix correction = worldBeforeMovement * m_Character.GetTransform().GetWorldMatrix().Invert();
    if (m_Character.m_AnimationController.GetAnimationState() != LucianAnimationState::RunTurn180)
    {
        m_Character.m_AnimationController.RebaseBlendSource(correction);
    }
    else
    {
        m_Character.m_AnimationController.RebaseEarlyBlendSource(correction);
    }
}
