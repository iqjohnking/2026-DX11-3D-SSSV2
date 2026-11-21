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
    if (!input.IsRunRequested)
    {
        const LucianActionSettings* settings = m_Character.m_ActionSettings.Find(m_ActionState);
        if (settings)
        {
            const float releaseEndSeconds = std::max(GetCurrentPhaseElapsedSeconds() + settings->DecelerationSeconds, settings->MinDurationSeconds);
            m_DashEndSeconds = std::min(m_DashEndSeconds, releaseEndSeconds);
        }
    }
    if (GetCurrentPhaseElapsedSeconds() >= GetCurrentPhaseDurationSeconds())
    {
        if (HasDirection(input.Direction))
        {
            m_HasRunIntent = true;
        }
        FinishAction();
    }
}
