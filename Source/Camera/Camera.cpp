#include "Camera/Camera.h"

#include <cmath>

bool Camera::SetView(const DirectX::SimpleMath::Vector3& position, const DirectX::SimpleMath::Vector3& target)
{
    const DirectX::SimpleMath::Vector3 direction = target - position;
    if (!std::isfinite(direction.x) || !std::isfinite(direction.y) || !std::isfinite(direction.z) ||
        direction.LengthSquared() < 1.0e-6f ||
        direction.Cross(DirectX::SimpleMath::Vector3::Up).LengthSquared() < 1.0e-6f)
    {
        return false;
    }
    m_Position = position;
    m_Target = target;
    return true;
}
bool Camera::SetPerspective(float fieldOfView, float nearPlane, float farPlane)
{
    if (!std::isfinite(fieldOfView) || !std::isfinite(nearPlane) || !std::isfinite(farPlane) ||
        fieldOfView <= 0.0f || fieldOfView >= DirectX::XM_PI || nearPlane <= 0.0f || farPlane <= nearPlane)
    {
        return false;
    }
    m_FieldOfView = fieldOfView;
    m_NearPlane = nearPlane;
    m_FarPlane = farPlane;
    return true;
}
DirectX::SimpleMath::Matrix Camera::GetViewMatrix() const
{
    DirectX::SimpleMath::Vector3 forward = m_Target - m_Position;
    forward.Normalize();
    const DirectX::SimpleMath::Vector3 up = DirectX::SimpleMath::Vector3::Transform(
        DirectX::SimpleMath::Vector3::Up, DirectX::SimpleMath::Quaternion::CreateFromAxisAngle(forward, m_Roll));
    return DirectX::SimpleMath::Matrix(DirectX::XMMatrixLookAtLH(
        m_Position,
        m_Target,
        up));
}
DirectX::SimpleMath::Matrix Camera::GetProjectionMatrix(float aspectRatio) const
{
    if (!std::isfinite(aspectRatio) || aspectRatio <= 0.0f)
    {
        aspectRatio = 1.0f;
    }
    return DirectX::SimpleMath::Matrix(DirectX::XMMatrixPerspectiveFovLH(
        m_FieldOfView,
        aspectRatio,
        m_NearPlane,
        m_FarPlane));
}

std::optional<DirectX::SimpleMath::Vector2> Camera::ProjectToScreen(const DirectX::SimpleMath::Vector3& position, float width, float height) const
{
    using namespace DirectX::SimpleMath;
    if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0f || height <= 0.0f) return std::nullopt;

    const Vector4 clip = Vector4::Transform(Vector4(position.x, position.y, position.z, 1.0f), GetViewMatrix() * GetProjectionMatrix(width / height));
    // 除算前に背面とクリップ範囲を調べ、鏡像やゼロ除算による表示の飛びを防ぐ。
    if (!std::isfinite(clip.x) || !std::isfinite(clip.y) || !std::isfinite(clip.z) || !std::isfinite(clip.w) ||
        clip.w <= 1.0e-6f || clip.z < 0.0f || clip.z > clip.w ||
        clip.x < -clip.w || clip.x > clip.w || clip.y < -clip.w || clip.y > clip.w) return std::nullopt;
    return Vector2{(clip.x / clip.w + 1.0f) * 0.5f * width, (1.0f - clip.y / clip.w) * 0.5f * height};
}
