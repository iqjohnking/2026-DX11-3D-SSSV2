#include "Graphics/Model/RampMesh.h"

#include <cmath>

using namespace DirectX::SimpleMath;

bool RampMesh::Create(float width, float height, float bottomLength, float topLength, float topPosition,
                      const std::optional<PlatformAtlasSettings>& atlas)
{
    Clear();
    if (!(IsPositiveDimension(width) && IsPositiveDimension(height) &&
        IsPositiveDimension(bottomLength) && IsPositiveDimension(topLength) && topLength <= bottomLength &&
        std::isfinite(topPosition) && topPosition >= 0.0f && topPosition <= 1.0f))
    {
        return false;
    }
    // 底面と頂部の Z 範囲から、台形断面の 8 頂点を求める。
    const float x = width * 0.5f;
    const float bottomStart = -bottomLength * 0.5f;
    const float bottomEnd = bottomLength * 0.5f;
    const float topStart = bottomStart + (bottomLength - topLength) * topPosition;
    const float topEnd = topStart + topLength;
    const std::array<Vector3, 8> points = {{
        {-x, 0.0f, bottomStart}, {x, 0.0f, bottomStart},
        {x, 0.0f, bottomEnd}, {-x, 0.0f, bottomEnd},
        {-x, height, topStart}, {x, height, topStart},
        {x, height, topEnd}, {-x, height, topEnd},
    }};
    constexpr size_t faces[][4] = {
        {0, 4, 5, 1}, {3, 2, 6, 7}, {4, 7, 6, 5},
        {0, 1, 2, 3}, {0, 3, 7, 4}, {1, 5, 6, 2},
    };
    for (const std::size_t (&face)[4] : faces)
    {
        AddQuad({{points[face[0]], points[face[1]],
                 points[face[2]], points[face[3]]}});
        if (atlas)
        {
            ApplyAtlas(m_Vertices.size() - 4, 4, *atlas);
        }
    }
    return true;
}
