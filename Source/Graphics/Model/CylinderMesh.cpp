#include "Graphics/Model/CylinderMesh.h"

#include <algorithm>
#include <cmath>

using namespace DirectX::SimpleMath;

bool CylinderMesh::Create(float radius, float height, unsigned int segments,
                          const std::optional<PlatformAtlasSettings>& atlas)
{
    Clear();
    if (!(IsPositiveDimension(radius) && IsPositiveDimension(height) && segments >= 3))
    {
        return false;
    }
    const float divisionCount = static_cast<float>(segments);
    const float y = height * 0.5f;
    const auto capUv = [&](const Vector3& point)
    {
        return Vector2(point.x + radius, point.z + radius) * 0.5f;
    };
    for (unsigned int i = 0; i < segments; ++i)
    {
        const float a = DirectX::XM_2PI * static_cast<float>(i) / divisionCount;
        const float b = DirectX::XM_2PI * static_cast<float>(i + 1) / divisionCount;
        const Vector3 bottomA(radius * std::cos(a), -y, radius * std::sin(a));
        const Vector3 bottomB(radius * std::cos(b), -y, radius * std::sin(b));
        const Vector3 topA(bottomA.x, y, bottomA.z), topB(bottomB.x, y, bottomB.z);
        AddQuad({{bottomA, topA, topB, bottomB}});
        // 側面の UV を周長に沿ってつなぎ、分割面ごとに画像が先頭へ戻るのを防ぐ。
        const float u0 = radius * a * 0.5f, u1 = radius * b * 0.5f;
        const Vector2 sideUv[] = {{u0, y}, {u0, 0.0f}, {u1, 0.0f}, {u1, y}};
        Vector3 tangent = topB - topA;
        tangent.Normalize();
        const std::size_t first = m_Vertices.size() - 4;
        for (size_t side = 0; side < 4; ++side)
        {
            m_Vertices[first + side].Uv = sideUv[side];
            m_Vertices[first + side].Tangent = tangent;
        }
        if (atlas)
        {
            // 側面は周方向に一続きで貼る。一周の繰り返し数を整数にして、継ぎ目で画像を切らない。
            // shortcut: Transform の拡大率が 1 以外だと継ぎ目が出る。半径で寸法を指定すれば避けられる。
            for (std::size_t corner = 0; corner < 4; ++corner)
            {
                Vertex3D& vertex = m_Vertices[first + corner];
                const Vector2 size = SetAtlasRegion(vertex, atlas->Sides, atlas->UnitsPerCell);
                const float repeats = std::max(1.0f, std::round(DirectX::XM_2PI * radius / size.x));
                const float segment = static_cast<float>((corner < 2) ? i : i + 1);
                const float depth = y - vertex.Position.y;
                vertex.Color = {repeats * segment / divisionCount, depth / size.y,
                    DirectX::XM_2PI * radius * segment / divisionCount, height - depth};
            }
        }
    }
    // ふたは上面と下面をそれぞれ連続させ、円全体を一枚の面として貼る。
    for (const bool isTop : {true, false})
    {
        const std::size_t capStart = m_Vertices.size();
        for (unsigned int i = 0; i < segments; ++i)
        {
            const float a = DirectX::XM_2PI * static_cast<float>(i) / divisionCount;
            const float b = DirectX::XM_2PI * static_cast<float>(i + 1) / divisionCount;
            const float capY = isTop ? y : -y;
            const Vector3 center(0.0f, capY, 0.0f);
            Vector3 first(radius * std::cos(a), capY, radius * std::sin(a));
            Vector3 second(radius * std::cos(b), capY, radius * std::sin(b));
            if (isTop) std::swap(first, second);
            AddTriangle({{center, first, second}}, {{capUv(center), capUv(first), capUv(second)}});
        }
        if (atlas)
        {
            ApplyAtlas(capStart, m_Vertices.size() - capStart, *atlas);
        }
    }
    return true;
}
