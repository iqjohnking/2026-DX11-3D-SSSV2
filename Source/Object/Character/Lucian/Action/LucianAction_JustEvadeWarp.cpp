/// @file
/// @brief ジャスト回避後の軽攻撃。姿を消して敵の手前へ移り、現れてから通常攻撃 A か空中攻撃へ続ける。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "Collision/CollisionGeometry.h"
#include "Collision/CollisionSystem.h"
#include "Object/Character/Lucian/LucianCharacter.h"

using Vector3 = DirectX::SimpleMath::Vector3;

namespace
{
    // この差までは同じ床にいるとみなし、地面に沿って進む。
    constexpr float kSameHeightTolerance = 0.5f;
    // 止まる位置まであとこの距離なら、消えずにそのまま攻撃する。
    constexpr float kAlreadyInFrontDistance = 0.3f;

    float GetFootHeight(const BoundingCapsule& capsule)
    {
        return std::min(capsule.StartPoint.y, capsule.EndPoint.y) - capsule.Radius;
    }

    // 敵の足元の高さを基準に、position の真下（真上）の床を探す。なければ敵の足元の高さを返す。
    float FindFloorHeight(const Vector3& position, float footHeight)
    {
        constexpr float kSearchHeight = 1.0f;
        const Segment ray{{position.x, footHeight + kSearchHeight, position.z}, {position.x, footHeight - kSearchHeight, position.z}};
        float hitT = 1.0f;
        if (!CollisionSystem::GetInstance()->RaycastStage(ray, hitT)) return footHeight;

        return ray.StartPoint.y + (ray.EndPoint.y - ray.StartPoint.y) * hitT;
    }
}

// ===== 開始 =====

bool LucianActionController::BeginJustEvadeWarp()
{
    const CharacterBase* target = m_Character.FindJustEvadeTarget(m_JustEvadeAttackerId, LucianCharacter::EvadeTarget::LockFirst);
    if (!target) return false;

    const CharacterMovementComponent& movement = m_Character.GetMovement();
    const Vector3 position = m_Character.GetWorldPosition();
    const BoundingCapsule& body = movement.GetCapsule();
    const BoundingCapsule& targetBody = target->GetMovement().GetCapsule();

    // 水平：主役のいる側で、敵の体の表面から StopDistance 手前。横移動の区域では移動軸の上だけを動く。
    Vector3 toTarget = (targetBody.StartPoint + targetBody.EndPoint) * 0.5f - position;
    if (const std::optional<Vector3> railPoint = movement.FindRailPathPoint(position + toTarget))
    {
        toTarget = *railPoint - position;
    }
    toTarget.y = 0.0f;
    Vector3 direction = movement.ConstrainAreaDirection(toTarget);
    if (!HasDirection(direction))
    {
        // 敵の真下・真上にいるときは、今の正面を敵の側とみなす。
        direction = Vector3::TransformNormal(Vector3::Forward, DirectX::SimpleMath::Matrix::CreateRotationY(m_ActionStartYaw));
        direction = movement.ConstrainAreaDirection(direction);
        if (!HasDirection(direction)) return false;
    }
    direction.Normalize();
    const float stopDistance = targetBody.Radius + m_Character.m_ActionSettings.JustEvadeWarpMove.StopDistance;
    const float travelDistance = toTarget.Dot(direction) - stopDistance;
    Vector3 displacement = direction * travelDistance;
    if (const std::optional<Vector3> railPoint = movement.FindRailPathPoint(position + displacement))
    {
        displacement = *railPoint - position;
    }

    // 上下：地上の敵なら床へ降り、空中の敵なら体の中心の高さを合わせる。
    const bool isTargetGrounded = target->GetMovement().IsGrounded();
    displacement.y = isTargetGrounded ?
        FindFloorHeight(position + displacement, GetFootHeight(targetBody)) - position.y :
        (targetBody.StartPoint.y + targetBody.EndPoint.y - body.StartPoint.y - body.EndPoint.y) * 0.5f;
    const bool isSameHeight = std::abs(displacement.y) <= kSameHeightTolerance;

    m_JustEvadeWarpDirection = direction;
    if (travelDistance <= kAlreadyInFrontDistance && isSameHeight)
    {
        StopSlowMotion();
        return BeginJustEvadeWarpAttack();
    }
    if (isTargetGrounded && isSameHeight && movement.IsGrounded())
    {
        // 同じ床の上は歩きと同じ接地で進み、小さな段差に引っかからないようにする。
        displacement.y = 0.0f;
    }
    if (!BeginActionAnimation(ActionState::JustEvadeWarp)) return false;

    StopSlowMotion();
    InitializeActionState(ActionState::JustEvadeWarp);
    FaceSpinExit(direction);
    ResetForActionStart();
    m_HasRunIntent = false;
    // 座標を飛ばさず速い移動で運び、壁や床の衝突をいつもどおり解く。
    m_Character.GetMovement().StartPull(displacement, GetCurrentPhaseDurationSeconds());
    BeginActionEvents(true);
    return true;
}

// 着いた場所に合わせて攻撃を始める。地上なら通常攻撃 A、空中なら空中攻撃。
bool LucianActionController::BeginJustEvadeWarpAttack()
{
    if (m_Character.GetMovement().IsGrounded())
    {
        return BeginAttackA(m_JustEvadeWarpDirection);
    }
    // 姿を現した時点で敵を向いているよう、旋回を待たずに向ける。
    FaceSpinExit(m_JustEvadeWarpDirection);
    return BeginAirAttack(ActionState::AirAttack, m_JustEvadeWarpDirection);
}

// ===== 毎フレーム =====

void LucianActionController::UpdateJustEvadeWarp(const Input&)
{
    // 長いフレームでは移動の方が遅れて終わるため、両方を待つ。
    if (!IsPhaseFinished() || m_Character.GetMovement().IsPullActive()) return;

    if (!BeginJustEvadeWarpAttack())
    {
        FinishAction();
    }
}

void LucianActionController::MoveJustEvadeWarp(MoveStep& step)
{
    CharacterMovementComponent& movement = m_Character.GetMovement();
    movement.Update(m_Character, step.StageCollision, {}, step.DeltaTime);
    if (!movement.IsPullActive())
    {
        // 上下の速度が残っている間は接地しないため、止まった位置で接地を確かめ直す。
        movement.Update(m_Character, step.StageCollision, {}, 0.0f);
    }
}

// ===== 細部 =====

// 移動の速さを次の攻撃へ持ち込まない。隠れている間に大きく振れた布と耳も戻す。
void LucianActionController::EndJustEvadeWarp()
{
    CharacterMovementComponent& movement = m_Character.GetMovement();
    movement.StopPull();
    movement.StopHorizontalMovement();
    movement.ResetVerticalVelocity();
    m_Character.m_SecondaryMotion.ResetMotion();
}
