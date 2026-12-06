#include "Object/Terrain/StageCylinder.h"

#include <utility>

using namespace DirectX::SimpleMath;

StageCylinder::StageCylinder(float radius, float height)
    : StageTerrainBase(Color(0.95f, 0.65f, 0.35f, 1.0f)),
      m_Radius(PositiveDimension(radius)), m_Height(PositiveDimension(height))
{
    m_Mesh.Create(m_Radius, m_Height);
}

bool StageCylinder::SetSize(float radius, float height, std::string& error)
{
    CylinderMesh mesh;
    if (!mesh.Create(radius, height))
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
    Vector3 scale = GetTransform().GetScale();
    // 円柱 Collider は真円なので、横方向は X の拡大率に統一する。
    scale.z = scale.x;
    GetTransform().SetScale(scale);
}

void StageCylinder::UpdateCollision()
{
    Collider* collider = GetTerrainCollider();
    if (!collider)
    {
        return;
    }
    const Transform& transform = GetTransform();
    collider->shape = ColliderShape::Cylinder;
    collider->cylinder = {transform.GetPosition(), m_Radius * transform.GetScale().x,
                          m_Height * transform.GetScale().y};
}
