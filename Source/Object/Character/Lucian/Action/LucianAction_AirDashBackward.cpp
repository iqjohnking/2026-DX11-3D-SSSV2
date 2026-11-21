#include "Object/Character/Lucian/Action/LucianActionController.h"

#include <algorithm>

#include "Object/Character/Lucian/LucianCharacter.h"

bool LucianActionController::BeginAirDashBackward(const DirectX::SimpleMath::Vector3& direction)
{
    if (!BeginActionAnimation(ActionState::AirDashBackward)) return false;

    InitializeActionState(ActionState::AirDashBackward);
    ResetForActionStart();
    m_HasUsedAirDash = true;
    m_CanContinueDashAsRun = false;
    m_Character.GetMovement().ResetVerticalVelocity();
    EnterDash(direction);
    BeginActionEvents(true);
    return true;
}

void LucianActionController::UpdateAirDashBackward(const Input& input)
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
