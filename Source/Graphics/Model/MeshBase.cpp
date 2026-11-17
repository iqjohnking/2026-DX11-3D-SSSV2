#include "Graphics/Model/MeshBase.h"

#include <cmath>

using namespace DirectX::SimpleMath;

namespace
{
Vector3 Normalized(Vector3 value)
{
    value.Normalize();
    return value;
}

Vertex3D MakeVertex(const Vector3& point, const Vector3& normal, const Vector3& tangent, const Vector2& uv)
{
    Vertex3D vertex{};
    vertex.Position = point;
    vertex.Normal = normal;
    vertex.Tangent = tangent;
    vertex.Uv = uv;
    vertex.Color = Color(1.0f, 1.0f, 1.0f, 1.0f);
    return vertex;
}
}

bool MeshBase::IsPositiveDimension(float value)
{
    return std::isfinite(value) && value > 0.0f;
}

void MeshBase::AddQuad(const std::array<Vector3, 4>& points)
{
    const unsigned int base = static_cast<unsigned int>(m_Vertices.size());
    const Vector3 normal = Normalized((points[1] - points[0]).Cross(points[2] - points[0]));
    const Vector3 tangent = Normalized(points[1] - points[0]);
    // 2 色の画像を 2 ローカル単位ごとに繰り返し、1 マスを 1 単位にする。
    const float u = (points[1] - points[0]).Length() * 0.5f;
    const float v = (points[3] - points[0]).Length() * 0.5f;
    const Vector2 uv[] = {{0.0f, 0.0f}, {u, 0.0f}, {u, v}, {0.0f, v}};
    for (size_t i = 0; i < points.size(); ++i)
    {
        m_Vertices.push_back(MakeVertex(points[i], normal, tangent, uv[i]));
    }
    m_Indices.insert(m_Indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

void MeshBase::AddTriangle(
    const std::array<Vector3, 3>& points,
    const std::array<Vector2, 3>& uv)
{
    const unsigned int base = static_cast<unsigned int>(m_Vertices.size());
    const Vector3 normal = Normalized((points[1] - points[0]).Cross(points[2] - points[0]));
    const Vector3 tangent = Normalized(points[1] - points[0]);
    for (size_t i = 0; i < points.size(); ++i)
    {
        m_Vertices.push_back(MakeVertex(points[i], normal, tangent, uv[i]));
    }
    m_Indices.insert(m_Indices.end(), {base, base + 1, base + 2});
}
