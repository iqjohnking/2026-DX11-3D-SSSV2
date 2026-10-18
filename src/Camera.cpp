#include "Camera.h"

#include <cmath>

bool Camera::SetView(const DirectX::SimpleMath::Vector3& position, const DirectX::SimpleMath::Vector3& target)
{
    const DirectX::SimpleMath::Vector3 direction = target - position;
    if (!std::isfinite(direction.x) || !std::isfinite(direction.y) || !std::isfinite(direction.z) ||
        direction.LengthSquared() < 1.0e-6f ||
        direction.Cross(DirectX::SimpleMath::Vector3::Up).LengthSquared() < 1.0e-6f)
        return false;
    m_Position = position;
    m_Target = target;
    return true;
}
bool Camera::SetPerspective(float fieldOfView, float nearPlane, float farPlane)
{
    if (!std::isfinite(fieldOfView) || !std::isfinite(nearPlane) || !std::isfinite(farPlane) ||
        fieldOfView <= 0.0f || fieldOfView >= DirectX::XM_PI || nearPlane <= 0.0f || farPlane <= nearPlane)
        return false;
    m_FieldOfView = fieldOfView;
    m_NearPlane = nearPlane;
    m_FarPlane = farPlane;
    return true;
}
DirectX::SimpleMath::Matrix Camera::GetViewMatrix() const
{
    return DirectX::SimpleMath::Matrix(DirectX::XMMatrixLookAtLH(
        m_Position,
        m_Target,
        DirectX::SimpleMath::Vector3::Up));
}
DirectX::SimpleMath::Matrix Camera::GetProjectionMatrix(float aspectRatio) const
{
    if (!std::isfinite(aspectRatio) || aspectRatio <= 0.0f)
        aspectRatio = 1.0f;
    return DirectX::SimpleMath::Matrix(DirectX::XMMatrixPerspectiveFovLH(
        m_FieldOfView,
        aspectRatio,
        m_NearPlane,
        m_FarPlane));
}
