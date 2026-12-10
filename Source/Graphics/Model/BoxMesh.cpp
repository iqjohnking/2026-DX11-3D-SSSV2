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
            ApplyAtlas(i, 4, *atlas);
        }
    }
    return true;
}
