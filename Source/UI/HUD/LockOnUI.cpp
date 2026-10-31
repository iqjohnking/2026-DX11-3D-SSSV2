#include "UI/HUD/LockOnUI.h"

#include <memory>

#include "Camera/Camera.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ColorSpace.h"
#include "Graphics/Material/Texture.h"

bool LockOnUI::Initialize(const LockOnUISettings& settings, std::string& error)
{
    // 単色の SpriteUI を四辺で使い回し、専用素材や描画系を増やさない。
    std::shared_ptr<Texture> texture = std::make_shared<Texture>();
    if (!texture->CreateWhite())
    {
        error = "Cannot create lock-on UI texture.";
        return false;
    }
    if (!m_Frame.Initialize(texture, error)) return false;

    if (!m_Frame.SetPivot({0.0f, 0.0f}) || !m_Frame.SetColor(ColorSpace::SrgbToLinear(settings.Color)))
    {
        error = "Invalid lock-on UI appearance.";
        return false;
    }
    m_Settings = settings;
    return true;
}

void LockOnUI::DrawEdge(float left, float top, float width, float height)
{
    if (!m_Frame.SetSize({width, height})) return;

    m_Frame.GetTransform().SetPosition({left, top, 0.0f});
    m_Frame.Draw();
}

void LockOnUI::Draw(Renderer& renderer, const Camera& camera, const DirectX::SimpleMath::Vector3& position, float scale)
{
    // Renderer は既に 2D 投影へ切り替わっているため、描画中の Camera から変換する。
    const std::optional<DirectX::SimpleMath::Vector2> screen = camera.ProjectToScreen(position, static_cast<float>(renderer.GetWidth()), static_cast<float>(renderer.GetHeight()));
    if (!screen) return;

    const float size = m_Settings.Size * scale;
    const float thickness = m_Settings.Thickness * scale;
    const float left = screen->x - size * 0.5f;
    const float top = screen->y - size * 0.5f;
    DrawEdge(left, top, size, thickness);
    DrawEdge(left, top + size - thickness, size, thickness);
    DrawEdge(left, top + thickness, thickness, size - thickness * 2.0f);
    DrawEdge(left + size - thickness, top + thickness, thickness, size - thickness * 2.0f);
}
