/// @file
/// @brief 精密回避中の移動と専用の表示遷移を扱う。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include "Object/Character/Lucian/LucianCharacter.h"

// ===== 開始 =====

bool LucianActionController::BeginJustEvade()
{
    if (!BeginActionAnimation(ActionState::JustEvade)) return false;

    InitializeActionState(ActionState::JustEvade);
    ResetForActionStart();
    m_HasRunIntent = false;
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====

void LucianActionController::UpdateJustEvade(const Input&)
{
    // 一枚の姿勢を保ち、スローの実時間と同じ進度で旋回する。
    ApplySpinRotation();
    if (IsPhaseFinished())
    {
        FinishAction();
    }
}

// その場で回るだけで、水平には動かない。
void LucianActionController::MoveJustEvade(MoveStep&)
{
    m_PreviousMoveDirection = DirectX::SimpleMath::Vector3::Zero;
}

// 終了先は予告しない。
void LucianActionController::SelectJustEvadeEarlyTransition(const Input&, EarlyTransitionTarget& earlyTransitionTarget) const
{
    earlyTransitionTarget.Animation.reset();
}
