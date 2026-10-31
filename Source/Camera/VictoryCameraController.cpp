#include "Camera/VictoryCameraController.h"

#include <algorithm>
#include <cmath>

using namespace DirectX::SimpleMath;

bool VictoryCameraController::Initialize(const Camera& camera, const Matrix& playerWorld, const VictoryCameraSettings& settings)
{
    if (!std::isfinite(settings.DurationSeconds) || settings.DurationSeconds <= 0.0f) return false;

    const Vector3 position = Vector3::Transform(settings.PositionOffset, playerWorld);
    const Vector3 target = Vector3::Transform(settings.LookAtOffset, playerWorld);
    Camera candidate = camera;
    if (!candidate.SetView(position, target)) return false;

    m_EndPosition = position;
    m_EndTarget = target;
    m_DurationSeconds = settings.DurationSeconds;
    ResetFromCamera(camera);
    return true;
}

void VictoryCameraController::ResetFromCamera(const Camera& camera)
{
    m_StartPosition = camera.GetPosition();
    m_StartTarget = camera.GetTarget();
    m_ElapsedSeconds = 0.0f;
}

void VictoryCameraController::Update(Camera& camera, float deltaTime)
{
    if (!std::isfinite(deltaTime) || deltaTime < 0.0f || m_DurationSeconds <= 0.0f) return;

    m_ElapsedSeconds = std::min(m_DurationSeconds, m_ElapsedSeconds + deltaTime);
    const float progress = m_ElapsedSeconds / m_DurationSeconds;
    const float blend = progress * progress * (3.0f - 2.0f * progress);
    const Vector3 position = Vector3::Lerp(m_StartPosition, m_EndPosition, blend);
    const Vector3 target = Vector3::Lerp(m_StartTarget, m_EndTarget, blend);
    // 中間の注視方向が退化した場合は、有効な最終方向を使う。
    if (!camera.SetView(position, target))
    {
        camera.SetView(position, position + m_EndTarget - m_EndPosition);
    }
}
