/// @file
/// @brief 回転中も開始時に決めた方向へ進み、回転を終えたときに進行方向を向く。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

using ActionState = LucianActionController::ActionState;
using Vector3 = DirectX::SimpleMath::Vector3;
using Matrix = DirectX::SimpleMath::Matrix;

// ===== 開始 =====

// 表示を切り替えてから正式な状態・時計・刀を準備する。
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

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

// 回り終えたら、直進してきた方向を向いて戦闘待機へ戻る。
void LucianActionController::UpdateSpinAttack(const Input&)
{
    if (IsPhaseFinished())
    {
        FaceSpinExit(m_AttackMoveDirection);
        FinishAction();
    }
}

// 回転を進め、開始時に決めた方向へ、回転とは独立に一定の速さで進む。
void LucianActionController::MoveSpinAttack(MoveStep& step)
{
    ApplySpinRotation(true);
    const LucianActionSettings* settings = GetCurrentActionSettings();
    if (settings)
    {
        step.Velocity = m_AttackMoveDirection * settings->MaxSpeed;
    }
}

// ===== 細部 =====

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
