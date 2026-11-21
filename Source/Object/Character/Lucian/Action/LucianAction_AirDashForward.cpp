#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>

#include "Object/Character/Lucian/LucianCharacter.h"

bool LucianActionController::BeginAirDashForward(const DirectX::SimpleMath::Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::AirDashForward)) return false;

    InitializeActionState(ActionState::AirDashForward);
    ResetForActionStart();
    m_HasUsedAirDash = true;
    m_CanContinueDashAsRun = false;
    m_Character.GetMovement().ResetVerticalVelocity();
    EnterDash(direction);
    BeginActionEvents(true);
    return true;
}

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
