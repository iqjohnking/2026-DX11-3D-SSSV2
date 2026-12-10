#include "Object/Terrain/StageRamp.h"

#include <algorithm>
#include <cmath>
#include <utility>

using namespace DirectX::SimpleMath;

StageRamp::StageRamp(float width, float height, float bottomLength, float topLength, float topPosition,
                     const std::optional<PlatformAtlasSettings>& atlas)
    : StageTerrainBase(Color(0.7f, 0.85f, 0.45f, 1.0f)),
      m_Width(PositiveDimension(width)), m_Height(PositiveDimension(height)),
      m_BottomLength(PositiveDimension(bottomLength)),
      m_TopLength(std::min(PositiveDimension(topLength), m_BottomLength)),
      m_TopPosition(std::isfinite(topPosition) ? std::clamp(topPosition, 0.0f, 1.0f) : 1.0f)
{
    m_Mesh.Create(m_Width, m_Height, m_BottomLength, m_TopLength, m_TopPosition, atlas);
}

bool StageRamp::SetSize(float width, float height, float bottomLength, float topLength, float topPosition,
                        std::string& error, const std::optional<PlatformAtlasSettings>& atlas)
{
    RampMesh mesh;
    if (!mesh.Create(width, height, bottomLength, topLength, topPosition, atlas))
    {
        error = "Invalid Ramp size: dimensions must be positive, top length <= bottom length, top position 0 to 1.";
        return false;
    }
    if (!RebuildModel(mesh, error))
    {
        return false;
    }
    m_Mesh = std::move(mesh);
    m_Width = width;
    m_Height = height;
    m_BottomLength = bottomLength;
    m_TopLength = topLength;
    m_TopPosition = topPosition;
    UpdateCollision();
    return true;
}

void StageRamp::UpdateCollision()
{
    Collider* collider = GetTerrainCollider();
    if (!collider)
    {
        return;
    }
    const Transform transform = GetWorldTransform();
    const Vector3 scale = transform.GetScale();
    const Vector3& rotation = transform.GetRotation();
    collider->shape = ColliderShape::Ramp;
    collider->ramp = SetRamp(
        transform.GetPosition(),
        Matrix::CreateFromYawPitchRoll(rotation.y, rotation.x, rotation.z),
        m_Width * scale.x,
        m_Height * scale.y,
        m_BottomLength * scale.z,
        m_TopLength * scale.z,
        m_TopPosition);
}
