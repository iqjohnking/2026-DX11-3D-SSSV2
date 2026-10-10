#include "StageGround.h"

using namespace DirectX::SimpleMath;

StageGround::StageGround(float width, float depth)
    : StageTerrainBase(Color(0.8f, 0.8f, 0.8f, 1.0f)),
      m_Width(PositiveDimension(width)), m_Depth(PositiveDimension(depth))
{
    m_Mesh.Create(m_Width, m_Depth);
}

void StageGround::UpdateCollision()
{
    auto* collider = GetTerrainCollider();
    if (!collider)
        return;
    collider->type = ColliderType::Quad;
    const Matrix world = GetTransform().GetWorldMatrix();
    // 描画した四隅から直接作り、有限の地面と衝突範囲を一致させる。
    for (size_t i = 0; i < collider->quad.Corners.size(); ++i)
        collider->quad.Corners[i] = Vector3::Transform(m_Mesh.GetVertices()[i].Position, world);
}
