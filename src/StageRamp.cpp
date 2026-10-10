#include "StageRamp.h"

#include <algorithm>
#include <cmath>

using namespace DirectX::SimpleMath;

StageRamp::StageRamp(float width, float height, float bottomLength, float topLength, float topPosition)
    : StageTerrainBase(Color(0.7f, 0.85f, 0.45f, 1.0f)),
      m_Width(PositiveDimension(width)), m_Height(PositiveDimension(height)),
      m_BottomLength(PositiveDimension(bottomLength)),
      m_TopLength(std::min(PositiveDimension(topLength), m_BottomLength)),
      m_TopPosition(std::isfinite(topPosition) ? std::clamp(topPosition, 0.0f, 1.0f) : 1.0f)
{
    m_Mesh.Create(m_Width, m_Height, m_BottomLength, m_TopLength, m_TopPosition);
}

void StageRamp::UpdateCollision()
{
    auto* collider = GetTerrainCollider();
    if (!collider)
        return;
    const auto& transform = GetTransform();
    const auto scale = transform.GetScale();
    collider->type = ColliderType::Ramp;
    collider->ramp = SetRamp(transform.GetPosition(), transform.GetRotation().y,
        m_Width * scale.x, m_Height * scale.y, m_BottomLength * scale.z, m_TopLength * scale.z, m_TopPosition);
}
