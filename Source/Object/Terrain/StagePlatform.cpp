#include "Object/Terrain/StagePlatform.h"

#include <utility>

using namespace DirectX::SimpleMath;

StagePlatform::StagePlatform(float width, float height, float depth, const std::optional<PlatformAtlasSettings>& atlas)
    : StageTerrainBase(Color(0.6f, 0.75f, 0.95f, 1.0f)),
      m_Width(PositiveDimension(width)), m_Height(PositiveDimension(height)), m_Depth(PositiveDimension(depth))
{
    m_Mesh.Create(m_Width, m_Height, m_Depth, atlas);
}

bool StagePlatform::SetSize(const Vector3& size, std::string& error, const std::optional<PlatformAtlasSettings>& atlas)
{
    BoxMesh mesh;
    if (!mesh.Create(size.x, size.y, size.z, atlas))
    {
        error = "Platform size must be finite and positive.";
        return false;
    }
    if (!RebuildModel(mesh, error))
    {
        return false;
    }
    m_Mesh = std::move(mesh);
    m_Width = size.x;
    m_Height = size.y;
    m_Depth = size.z;
    UpdateCollision();
    return true;
}

void StagePlatform::UpdateCollision()
{
    Collider* collider = GetTerrainCollider();
    if (!collider)
    {
        return;
    }
    const Transform transform = GetWorldTransform();
    const Vector3 size = Vector3(m_Width, m_Height, m_Depth) * transform.GetScale();
    collider->shape = ColliderShape::OBB;
    collider->obb = SetOBB(transform.GetRotation(), transform.GetPosition(), size.x, size.y, size.z);
}
