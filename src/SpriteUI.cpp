#include "SpriteUI.h"

using namespace DirectX::SimpleMath;

void SpriteUI::Draw()
{
    const auto& transform = GetTransform();
    const auto& position = transform.GetPosition();
    const auto& scale = transform.GetScale();
    const Matrix world = Matrix::CreateScale(scale.x, scale.y, 1.0f) *
        Matrix::CreateRotationZ(transform.GetRotation().z) *
        Matrix::CreateTranslation(position.x, position.y, 0.0f);
    DrawQuad(world);
}
