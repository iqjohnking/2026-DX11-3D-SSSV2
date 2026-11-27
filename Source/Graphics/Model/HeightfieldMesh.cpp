#include "Graphics/Model/HeightfieldMesh.h"

#include <algorithm>

#include "Collision/HeightfieldCollider.h"

using namespace DirectX::SimpleMath;

bool HeightfieldMesh::Create(const HeightfieldGrid& grid)
{
    Clear();
    if (grid.CountX < 2 || grid.CountZ < 2 ||
        grid.Heights.size() != static_cast<std::size_t>(grid.CountX) * grid.CountZ)
    {
        return false;
    }
    const float cellX = grid.GetCellX();
    const float cellZ = grid.GetCellZ();
    m_Vertices.reserve(grid.Heights.size());
    for (int z = 0; z < grid.CountZ; ++z)
    {
        for (int x = 0; x < grid.CountX; ++x)
        {
            // 隣の頂点の高さの差から法線を求める（中心差分）。端は内側の頂点を使う。
            const int left = std::max(x - 1, 0), right = std::min(x + 1, grid.CountX - 1);
            const int back = std::max(z - 1, 0), front = std::min(z + 1, grid.CountZ - 1);
            const float slopeX = (grid.GetPoint(right, z).y - grid.GetPoint(left, z).y) / (cellX * (right - left));
            const float slopeZ = (grid.GetPoint(x, front).y - grid.GetPoint(x, back).y) / (cellZ * (front - back));
            Vector3 normal(-slopeX, 1.0f, -slopeZ);
            normal.Normalize();
            Vector3 tangent(1.0f, slopeX, 0.0f);
            tangent.Normalize();
            Vertex3D vertex{};
            vertex.Position = grid.GetPoint(x, z);
            vertex.Normal = normal;
            vertex.Tangent = tangent;
            vertex.Color = Color(1.0f, 1.0f, 1.0f, 1.0f);
            // MeshBase::AddQuad と同じく 2 ローカル単位で画像を 1 回繰り返す。
            vertex.Uv = Vector2(vertex.Position.x * 0.5f, -vertex.Position.z * 0.5f);
            m_Vertices.push_back(vertex);
        }
    }
    m_Indices.reserve(static_cast<std::size_t>(grid.CountX - 1) * (grid.CountZ - 1) * 6);
    for (int z = 0; z + 1 < grid.CountZ; ++z)
    {
        for (int x = 0; x + 1 < grid.CountX; ++x)
        {
            const unsigned int a = static_cast<unsigned int>(z * grid.CountX + x);       // (x0, z0)
            const unsigned int b = a + static_cast<unsigned int>(grid.CountX);           // (x0, z1)
            const unsigned int c = b + 1;                                                // (x1, z1)
            const unsigned int d = a + 1;                                                // (x1, z0)
            // HeightfieldGrid::Sample と同じ対角線で分ける。面の向きは PlaneMesh と同じ。
            m_Indices.insert(m_Indices.end(), {a, b, c, a, c, d});
        }
    }
    return true;
}
