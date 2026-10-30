#include "Graphics/Model/SphereMesh.h"

#include <cmath>
#include <numbers>

using namespace DirectX::SimpleMath;

bool SphereMesh::Create(float radius, unsigned int slices, unsigned int stacks)
{
    Clear();
    if (!(IsPositiveDimension(radius) && slices >= 3 && stacks >= 2))
    {
        return false;
    }
    constexpr float pi = std::numbers::pi_v<float>;
    for (unsigned int stack = 0; stack <= stacks; ++stack)
    {
        const float v = static_cast<float>(stack) / static_cast<float>(stacks);
        const float y = std::cos(v * pi);
        const float ring = std::sin(v * pi);
        for (unsigned int slice = 0; slice <= slices; ++slice)
        {
            const float u = static_cast<float>(slice) / static_cast<float>(slices);
            const float theta = u * 2.0f * pi;
            Vertex3D vertex{};
            vertex.Normal = Vector3(ring * std::cos(theta), y, ring * std::sin(theta));
            vertex.Normal.Normalize();
            vertex.Position = vertex.Normal * radius;
            vertex.Tangent = Vector3(-std::sin(theta), 0.0f, std::cos(theta));
            vertex.Color = Color(1.0f, 1.0f, 1.0f, 1.0f);
            vertex.Uv = Vector2(u, 1.0f - v);
            m_Vertices.push_back(vertex);
        }
    }
    // 各面の外積が外向きになる順序で並べる。
    const unsigned int stride = slices + 1;
    for (unsigned int stack = 0; stack < stacks; ++stack)
    {
        for (unsigned int slice = 0; slice < slices; ++slice)
        {
            const unsigned int a = stack * stride + slice;
            const unsigned int b = a + stride;
            m_Indices.insert(m_Indices.end(), {a, a + 1, b, a + 1, b + 1, b});
        }
    }
    return true;
}
