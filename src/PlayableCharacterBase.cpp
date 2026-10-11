#include "PlayableCharacterBase.h"

#include "InputActions.h"
#include "CameraManager.h"
#include "Camera.h"

DirectX::SimpleMath::Vector3 PlayableCharacterBase::GetMoveDirection() const
{
    using namespace DirectX::SimpleMath;
    if (!m_InputEnabled || !IsAlive()) return Vector3::Zero;
    const Vector3 input = InputActions::GetInstance()->GetValue(InputAction::Move);
    Vector3 forward(0.0f, 0.0f, 1.0f);
    if (const auto* camera = CameraManager::GetInstance()->GetCurrentCamera())
    {
        forward = camera->GetTarget() - camera->GetPosition();
        forward.y = 0.0f;
        if (forward.LengthSquared() > 1.0e-6f) forward.Normalize();
        else forward = Vector3(0.0f, 0.0f, 1.0f);
    }
    return forward * input.z + Vector3(forward.z, 0.0f, -forward.x) * input.x;
}
