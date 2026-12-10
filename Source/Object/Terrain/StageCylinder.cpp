#include "Object/Terrain/StageCylinder.h"

#include <utility>

using namespace DirectX::SimpleMath;

StageCylinder::StageCylinder(float radius, float height, const std::optional<PlatformAtlasSettings>& atlas)
    : StageTerrainBase(Color(0.95f, 0.65f, 0.35f, 1.0f)),
      m_Radius(PositiveDimension(radius)), m_Height(PositiveDimension(height))
{
    RequireUprightTransform();
    m_Mesh.Create(m_Radius, m_Height, 32, atlas);
}

bool StageCylinder::SetSize(float radius, float height, std::string& error, const std::optional<PlatformAtlasSettings>& atlas)
{
    CylinderMesh mesh;
    if (!mesh.Create(radius, height, 32, atlas))
    {
        error = "Cylinder radius and height must be finite and positive.";
        return false;
    }
    if (!RebuildModel(mesh, error))
    {
        return false;
    }
    m_Mesh = std::move(mesh);
    m_Radius = radius;
    m_Height = height;
    UpdateCollision();
    return true;
}

void StageCylinder::NormalizeTransform()
{
    StageTerrainBase::NormalizeTransform();
    Vector3 scale = GetLocalTransform().GetScale();
    // 円柱 Collider は真円なので、横方向は X の拡大率に統一する。
    scale.z = scale.x;
    SetLocalScale(scale);
}

void StageCylinder::UpdateCollision()
{
    Collider* collider = GetTerrainCollider();
    if (!collider)
    {
        return;
    }
    const Transform transform = GetWorldTransform();
    collider->shape = ColliderShape::Cylinder;
    collider->cylinder = {transform.GetPosition(), m_Radius * transform.GetScale().x,
                          m_Height * transform.GetScale().y};
}
