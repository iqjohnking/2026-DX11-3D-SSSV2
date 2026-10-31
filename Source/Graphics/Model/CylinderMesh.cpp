#include "Graphics/Model/CylinderMesh.h"

#include <cmath>
#include <numbers>

using namespace DirectX::SimpleMath;

bool CylinderMesh::Create(float radius, float height, unsigned int segments)
{
    Clear();
    if (!(IsPositiveDimension(radius) && IsPositiveDimension(height) && segments >= 3))
    {
        return false;
    }
    constexpr float twoPi = 2.0f * std::numbers::pi_v<float>;
    const float divisionCount = static_cast<float>(segments);
    const float y = height * 0.5f;
    const auto capUv = [&](const Vector3& point)
    {
        return Vector2(point.x + radius, point.z + radius) * 0.5f;
    };
    for (unsigned int i = 0; i < segments; ++i)
    {
        const float a = twoPi * static_cast<float>(i) / divisionCount;
        const float b = twoPi * static_cast<float>(i + 1) / divisionCount;
        const Vector3 bottomA(radius * std::cos(a), -y, radius * std::sin(a));
        const Vector3 bottomB(radius * std::cos(b), -y, radius * std::sin(b));
        const Vector3 topA(bottomA.x, y, bottomA.z), topB(bottomB.x, y, bottomB.z);
        const Vector3 topCenter(0.0f, y, 0.0f), bottomCenter(0.0f, -y, 0.0f);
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
        AddTriangle({{topCenter, topB, topA}}, {{capUv(topCenter), capUv(topB), capUv(topA)}});
        AddTriangle(
            {{bottomCenter, bottomA, bottomB}},
            {{capUv(bottomCenter), capUv(bottomA), capUv(bottomB)}});
    }
    return true;
}
