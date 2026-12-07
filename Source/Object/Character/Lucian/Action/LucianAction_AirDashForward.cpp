/// @file
/// @brief 前方空中ダッシュを開始し、縦速度をリセットする。移動と接地処理は後方と共用する。

#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>

#include "Object/Character/Lucian/LucianCharacter.h"

// ===== 開始 =====

bool LucianActionController::BeginAirDashForward(const DirectX::SimpleMath::Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::AirDashForward)) return false;

    InitializeActionState(ActionState::AirDashForward);
    ResetForActionStart();
    m_HasUsedAirDash = true;
    m_Character.GetMovement().ResetVerticalVelocity();
    EnterDash(direction);
    BeginActionEvents(true);
    return true;
}

// ===== 毎フレーム（呼ぶ順は LucianActionController::Update が決める）=====
// 移動（MoveAirDash）と接地（CheckGroundAirDash）は前後共通で LucianAction_Dash.cpp にある。

void LucianActionController::UpdateAirDashForward(const Input& input)
{
    UpdateDashLength(input);
    if (GetCurrentPhaseElapsedSeconds() >= GetCurrentPhaseDurationSeconds())
    {
        if (HasDirection(input.Direction))
        {
            m_HasRunIntent = true;
        }
        FinishAction();
    }
}
