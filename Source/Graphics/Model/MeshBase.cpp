#include "Graphics/Model/MeshBase.h"

#include <algorithm>
#include <cfloat>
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

Vector2 MeshBase::SetAtlasRegion(Vertex3D& vertex, const AtlasCellRect& rect, float unitsPerCell)
{
    constexpr float kCell = 1.0f / PlatformAtlasSettings::kGridSize;
    // VS は二つの UV の最小と最大から選択範囲を復元する。
    vertex.Uv = Vector2(static_cast<float>(rect.Left), static_cast<float>(rect.Top)) * kCell;
    vertex.Uv1 = Vector2(static_cast<float>(rect.Right + 1), static_cast<float>(rect.Bottom + 1)) * kCell;
    return Vector2(static_cast<float>(rect.Right - rect.Left + 1), static_cast<float>(rect.Bottom - rect.Top + 1)) * unitsPerCell;
}

void MeshBase::ApplyAtlas(std::size_t first, std::size_t count, const PlatformAtlasSettings& atlas)
{
    const Vector3 normal = m_Vertices[first].Normal;
    // 画像の右向き。水平な面は +X、それ以外は面に沿う水平方向にして、画像の上を高い側へ向ける。
    const Vector3 tangent = (std::abs(normal.y) > 0.999f) ? Vector3::UnitX : Normalized(normal.Cross(Vector3::UnitY));
    const Vector3 down = normal.Cross(tangent);
    float left = FLT_MAX, top = FLT_MAX, bottom = -FLT_MAX;
    for (std::size_t i = first; i < first + count; ++i)
    {
        left = std::min(left, m_Vertices[i].Position.Dot(tangent));
        top = std::min(top, m_Vertices[i].Position.Dot(down));
        bottom = std::max(bottom, m_Vertices[i].Position.Dot(down));
    }
    const AtlasCellRect& rect = (normal.y > 0.5f) ? atlas.Top : atlas.Sides;
    for (std::size_t i = first; i < first + count; ++i)
    {
        Vertex3D& vertex = m_Vertices[i];
        const Vector2 size = SetAtlasRegion(vertex, rect, atlas.UnitsPerCell);
        // この頂点シェーダーでは頂点色の RG に面のローカル繰り返し座標、BA に面の左端と下端からの実寸を渡す。
        const float u = vertex.Position.Dot(tangent) - left, v = vertex.Position.Dot(down) - top;
        vertex.Color = {u / size.x, v / size.y, u, bottom - top - v};
        vertex.Tangent = tangent;
    }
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
