#include "LucianActionController.h"

#include <algorithm>
#include <cmath>
#include "LucianCharacter.h"

using State = LucianActionController::State;
using Animation = LucianAnimationState;
using Mode = LucianCharacter::Mode;
using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

namespace
{
    bool HasDirection(const Vector3& direction) { return direction.LengthSquared() > 1.0e-6f; }
}
bool LucianActionController::CanStartRunTurn(const Vector3& direction) const
{
    Vector3 horizontal = direction;
    horizontal.y = 0.0f;
    if (m_WalkRequested || m_RunDirectionMemorySeconds <= 0.0f || !HasDirection(horizontal)) return false;
    horizontal.Normalize();
    return m_PreviousRunDirection.Dot(horizontal) <= m_Character.m_ActionSettings.RunTurn180.DirectionDot;
}

// ===== 走行転向: 開始時の座標系で Root Motion を一度だけ適用する =====
Vector3 LucianActionController::UpdateRunTurnVelocity(const Vector3& translation, float yaw, float deltaTime)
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

void LucianActionController::UpdateRunTurnCompletion()
{
    if (m_Character.m_Animation.HasFinished())
        FinishAction();
}
