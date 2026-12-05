#include "UI/HUD/CounterWarningUI.h"

#include <algorithm>
#include <optional>

#include "Camera/Camera.h"
#include "Graphics/Device/Renderer.h"

bool CounterWarningUI::Initialize(const CounterWarningUISettings& settings, std::string& error)
{
    return m_Line.Initialize(settings.Texture, error);
}

void CounterWarningUI::Draw(Renderer& renderer, const Camera& camera, const DirectX::SimpleMath::Vector3& position, float progress,
    CounterWarningType type, float scale)
{
    const float width = static_cast<float>(renderer.GetWidth());
    const float height = static_cast<float>(renderer.GetHeight());
    const std::optional<DirectX::SimpleMath::Vector2> screen = camera.ProjectToScreen(position, width, height);
    if (!screen) return;

    progress = std::clamp(progress, 0.0f, 1.0f);
    // 出始めは小さく見せ、画面の端まで伸ばす。線は予告の中間で最も太くなる。
    const float eased = progress * progress * (3.0f - 2.0f * progress);
    const float startLength = m_Settings.StartLength * scale;
    const float length = std::lerp(startLength, std::max(width, height), eased);
    // 最初は四枚の中心を重ね、内側の端を指定距離まで外へずらす。
    const float innerEdge = std::lerp(-0.5f * startLength, m_Settings.OutwardOffset * scale, eased);
    const float centerOffset = innerEdge + 0.5f * length;
    const float pulse = 4.0f * progress * (1.0f - progress);
    const float thickness = std::lerp(m_Settings.ThinThickness, m_Settings.PeakThickness, pulse) * scale;
    // 最後の 4 分の 1 で消える。
    const float alpha = m_Settings.Opacity * std::min(1.0f, (1.0f - progress) * 4.0f);
    DirectX::SimpleMath::Color color = (type == CounterWarningType::JustParry) ? m_Settings.JustParryColor : m_Settings.JustEvadeColor;
    color.w *= alpha;
    if (!m_Line.SetSize({length, thickness}) || !m_Line.SetColor(color)) return;

    Transform& transform = m_Line.GetTransform();
    const auto drawArm = [&](float offsetX, float offsetY, float angle)
    {
        transform.SetPosition({screen->x + offsetX, screen->y + offsetY, 0.0f});
        transform.SetRotation({0.0f, 0.0f, angle});
        m_Line.Draw();
    };
    drawArm(centerOffset, 0.0f, 0.0f);
    drawArm(-centerOffset, 0.0f, DirectX::XM_PI);
    drawArm(0.0f, centerOffset, DirectX::XM_PIDIV2);
    drawArm(0.0f, -centerOffset, -DirectX::XM_PIDIV2);
}
