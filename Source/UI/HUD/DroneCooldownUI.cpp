#include "UI/HUD/DroneCooldownUI.h"

#include <cmath>
#include <format>
#include <optional>

#include "Camera/Camera.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ColorSpace.h"
#include "Graphics/Text/TextRenderer.h"

using DirectX::SimpleMath::Vector2;

namespace
{
    // 画像の半幅に対する、盤の外周の半径。
    constexpr float kDialRadiusRatio = 0.96f;
    // 数字は残り秒数をこの値で数える。
    constexpr float kCountsPerSecond = 60.0f;
}

bool DroneCooldownUI::Initialize(const DroneCooldownUISettings& settings, std::string& error)
{
    if (!m_Dial.Initialize(settings.DialTexture, error) || !m_Ring.Initialize(error)) return false;

    m_Settings = settings;
    return true;
}

void DroneCooldownUI::Draw(Renderer& renderer, const Camera& camera, const DirectX::SimpleMath::Vector3& dronePosition,
    float remainingSeconds, float remainingRatio, float scale)
{
    const std::optional<Vector2> screen = camera.ProjectToScreen(dronePosition,
        static_cast<float>(renderer.GetWidth()), static_cast<float>(renderer.GetHeight()));
    if (!screen) return;

    const Vector2 center = *screen + m_Settings.Offset * scale;
    const float radius = m_Settings.Radius * scale;
    const float dialSize = radius * 2.0f / kDialRadiusRatio;
    if (m_Dial.SetSize({dialSize, dialSize}))
    {
        m_Dial.SetWorldPosition({center.x, center.y, 0.0f});
        m_Dial.Draw();
    }
    m_Ring.Draw(center, radius, m_Settings.RingThickness * scale, remainingRatio, ColorSpace::SrgbToLinear(m_Settings.RingColor));

    TextRenderer* text = renderer.GetTextRenderer();
    if (!text) return;

    TextStyle style;
    style.Size = m_Settings.FontSize * scale;
    style.Alignment = DWRITE_TEXT_ALIGNMENT_CENTER;
    style.Color = D2D1::ColorF(m_Settings.TextColor.x, m_Settings.TextColor.y, m_Settings.TextColor.z, m_Settings.TextColor.w);
    if (FAILED(text->SetFont(style))) return;

    const int count = static_cast<int>(std::ceil(remainingSeconds * kCountsPerSecond));
    text->DrawStringInBox(std::format(L"{:03}", count), {center.x - radius, center.y - radius}, {radius * 2.0f, radius * 2.0f});
}
