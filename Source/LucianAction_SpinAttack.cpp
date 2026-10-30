#include "LucianActionController.h"

#include "LucianCharacter.h"

using State = LucianActionController::State;
using Vector3 = DirectX::SimpleMath::Vector3;

// 開始時に決めた方向へ、回転とは独立に一定の速さで進む。
Vector3 LucianActionController::UpdateSpinAttackVelocity()
{
    ApplySpinRotation();
    const LucianActionSettings* settings = GetCurrentSettings();
    return settings ? m_AttackMoveDirection * settings->MaxSpeed : Vector3::Zero;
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
