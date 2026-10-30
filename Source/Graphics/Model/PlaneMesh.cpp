#include "Graphics/Model/PlaneMesh.h"

using namespace DirectX::SimpleMath;

bool PlaneMesh::Create(float width, float depth)
{
    Clear();
    if (!(IsPositiveDimension(width) && IsPositiveDimension(depth)))
    {
        return false;
    }
    const float x = width * 0.5f, z = depth * 0.5f;
    AddQuad({{{-x, 0.0f, -z}, {-x, 0.0f, z}, {x, 0.0f, z}, {x, 0.0f, -z}}});
    return true;
}
