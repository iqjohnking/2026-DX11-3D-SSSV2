#include "LucianActionController.h"

#include <optional>
#include "LucianCharacter.h"

using Vector3 = DirectX::SimpleMath::Vector3;

// 小さく跳ね上がり、固定姿勢のまま水平に回る。水平速度は開始前の慣性を保ち、入力では変えない。
void LucianActionController::ApplyAirAttackMovement(const StageCollisionData& collision, float deltaTime)
{
    CharacterMovementComponent& movement = m_Character.GetMovement();
    ApplySpinRotation();
    Vector3 velocity = movement.GetVelocity();
    velocity.y = 0.0f;
    // 跳ね上がりは上下速度を一度だけ置き換える。ジャンプではないため、ジャンプ回数とジャンプ表示には影響しない。
    std::optional<float> verticalVelocity;
    const float hopVelocity = m_Character.m_ActionSettings.AirAttack.JumpVelocity;
    if (m_IsAirAttackHopRequested && hopVelocity > 0.0f)
    {
        verticalVelocity = hopVelocity;
    }
    m_IsAirAttackHopRequested = false;
    movement.Update(m_Character.GetTransform(), collision, velocity, false, deltaTime, std::nullopt, true, false, verticalVelocity);
}

// 回り終えたら通常状態へ戻り、空中待機で落ちる。途中の接地は LandAirAttack が終える。
void LucianActionController::UpdateAirAttack(const Input& input)
{
    if (IsPhaseFinished())
    {
        FaceSpinExit(m_Character.GetLocomotionMoveDirection(input.Direction));
        FinishAction();
    }
}

// 回転中に接地したら中断し、この更新で着地へ移る。着地の向きは移動入力の方向（ワールド座標）へ揃える。
void LucianActionController::LandAirAttack(const Vector3& moveDirection)
{
    FaceSpinExit(moveDirection);
    FinishAction();
}

