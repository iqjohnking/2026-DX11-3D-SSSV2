#include "Graphics/Model/BoxMesh.h"

using namespace DirectX::SimpleMath;

bool BoxMesh::Create(float width, float height, float depth, const std::optional<PlatformAtlasSettings>& atlas)
{
    Clear();
    if (!(IsPositiveDimension(width) && IsPositiveDimension(height) && IsPositiveDimension(depth)))
    {
        return false;
    }
    const float x = width * 0.5f, y = height * 0.5f, z = depth * 0.5f;
    // 各面を外向きに並べ、面ごとに法線と UV を持たせる。
    AddQuad({{{-x, -y, -z}, {-x, y, -z}, {x, y, -z}, {x, -y, -z}}});
    AddQuad({{{x, -y, z}, {x, y, z}, {-x, y, z}, {-x, -y, z}}});
    AddQuad({{{-x, -y, z}, {-x, y, z}, {-x, y, -z}, {-x, -y, -z}}});
    AddQuad({{{x, -y, -z}, {x, y, -z}, {x, y, z}, {x, -y, z}}});
    AddQuad({{{-x, y, -z}, {-x, y, z}, {x, y, z}, {x, y, -z}}});
    AddQuad({{{-x, -y, z}, {-x, -y, -z}, {x, -y, -z}, {x, -y, z}}});
    if (atlas)
    {
        for (std::size_t i = 0; i < m_Vertices.size(); i += 4)
        {
            const AtlasCellRect& rect = (m_Vertices[i].Normal.y > 0.5f) ? atlas->Top : atlas->Sides;
            const float left = static_cast<float>(rect.Left) / PlatformAtlasSettings::kGridSize;
            const float top = static_cast<float>(rect.Top) / PlatformAtlasSettings::kGridSize;
            const float right = static_cast<float>(rect.Right + 1) / PlatformAtlasSettings::kGridSize;
            const float bottom = static_cast<float>(rect.Bottom + 1) / PlatformAtlasSettings::kGridSize;
            m_Vertices[i].Uv = {left, bottom};
            m_Vertices[i + 1].Uv = {left, top};
            m_Vertices[i + 2].Uv = {right, top};
            m_Vertices[i + 3].Uv = {right, bottom};
            Vector3 tangent = m_Vertices[i + 3].Position - m_Vertices[i].Position;
            const Vector3 vertical = m_Vertices[i].Position - m_Vertices[i + 1].Position;
            const float repeatU = tangent.Length() / (atlas->UnitsPerCell * (rect.Right - rect.Left + 1));
            const float repeatV = vertical.Length() / (atlas->UnitsPerCell * (rect.Bottom - rect.Top + 1));
            // この頂点シェーダーでは頂点色の RG に、面のローカル繰り返し座標を渡す。
            m_Vertices[i].Color = {0.0f, repeatV, 1.0f, 1.0f};
            m_Vertices[i + 1].Color = {0.0f, 0.0f, 1.0f, 1.0f};
            m_Vertices[i + 2].Color = {repeatU, 0.0f, 1.0f, 1.0f};
            m_Vertices[i + 3].Color = {repeatU, repeatV, 1.0f, 1.0f};
            tangent.Normalize();
            for (std::size_t corner = i; corner < i + 4; ++corner)
            {
                m_Vertices[corner].Tangent = tangent;
                // 対角の UV と組み合わせ、各頂点で同じ選択範囲を復元する。
                m_Vertices[corner].Uv1 = m_Vertices[i + (corner - i + 2) % 4].Uv;
            }
        }
    }
    return true;
}
