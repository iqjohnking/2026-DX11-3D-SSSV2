#include "UI/Elements/SpriteUI.h"

#include <algorithm>

using namespace DirectX::SimpleMath;

bool SpriteUI::FitToViewport(float width, float height, float aspectRatio)
{
    const float fittedWidth = std::min(width, height * aspectRatio);
    const float fittedHeight = fittedWidth / aspectRatio;
    if (!SetSize({fittedWidth, fittedHeight})) return false;

    SetPosition({(width - fittedWidth) * 0.5f, (height - fittedHeight) * 0.5f});
    return true;
}

void SpriteUI::Draw()
{
    DrawQuad(Matrix::CreateRotationZ(m_Rotation) * Matrix::CreateTranslation(m_Position.x, m_Position.y, 0.0f));
}
