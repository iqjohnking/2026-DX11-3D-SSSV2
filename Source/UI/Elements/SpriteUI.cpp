#include "UI/Elements/SpriteUI.h"

#include <algorithm>

using namespace DirectX::SimpleMath;

bool SpriteUI::FitToViewport(float width, float height, float aspectRatio)
{
    const float fittedWidth = std::min(width, height * aspectRatio);
    const float fittedHeight = fittedWidth / aspectRatio;
    if (!SetSize({fittedWidth, fittedHeight})) return false;

    SetWorldPosition({(width - fittedWidth) * 0.5f, (height - fittedHeight) * 0.5f, 0.0f});
    return true;
}

void SpriteUI::Draw()
{
    const Transform transform = GetWorldTransform();
    const Vector3& position = transform.GetPosition();
    const Vector3& scale = transform.GetScale();
    const Matrix world = Matrix::CreateScale(scale.x, scale.y, 1.0f) *
        Matrix::CreateRotationZ(transform.GetRotation().z) *
        Matrix::CreateTranslation(position.x, position.y, 0.0f);
    DrawQuad(world);
}
