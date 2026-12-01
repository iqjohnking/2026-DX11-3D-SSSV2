#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

using ActionState = LucianActionController::ActionState;
using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

// 開始：表示を切り替えてから正式な状態・時計・刀を準備する。
bool LucianActionController::BeginSpinAttack(const Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::SpinAttack)) return false;

    InitializeActionState(ActionState::SpinAttack);
    m_HasRunIntent = false;
    ResetForActionStart();
    EnterSwordAttack(direction);
    BeginActionEvents(true);
    return true;
}

// 開始時に決めた方向へ、回転とは独立に一定の速さで進む。
Vector3 LucianActionController::UpdateSpinAttackRotationAndVelocity()
{
    ApplySpinRotation(true);
    const LucianActionSettings* settings = GetCurrentActionSettings();
    if (settings)
    {
        return m_AttackMoveDirection * settings->MaxSpeed;
    }
    return Vector3::Zero;
}

Matrix LucianActionController::GetSpinAttackLeanWorld(Matrix world) const
{
    if (m_ActionState != ActionState::SpinAttack) return world;

    const LucianActionPhaseSettings* phase = GetCurrentPhaseSettings();
    if (!phase || phase->SpinLeanDegrees == 0.0f) return world;

    // 回転中も傾く先が変わらないよう、移動方向からワールド座標の軸を求める。
    const Vector3 axis = Vector3::Up.Cross(m_AttackMoveDirection);
    const Vector3 position = world.Translation();
    world.Translation(Vector3::Zero);
    world *= Matrix::CreateFromAxisAngle(axis, DirectX::XMConvertToRadians(phase->SpinLeanDegrees));
    world.Translation(position);
    return world;
}

// 回り終えたら、直進してきた方向を向いて戦闘待機へ戻る。
void LucianActionController::UpdateSpinAttack()
{
    if (IsPhaseFinished())
    {
        FaceSpinExit(m_AttackMoveDirection);
        FinishAction();
    }
}
