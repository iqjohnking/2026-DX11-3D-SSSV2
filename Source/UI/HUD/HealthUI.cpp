#include "UI/HUD/HealthUI.h"

#include <string>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Text/TextRenderer.h"

void HealthUI::Initialize(const HealthUISettings& settings, const std::wstring& label)
{
    m_Settings = settings;
    m_Label = label;
}

bool HealthUI::Draw(Renderer& renderer, int health, int maxHealth, float scale)
{
    TextRenderer* text = renderer.GetTextRenderer();
    if (!text) return false;

    TextStyle style;
    style.Size = m_Settings.FontSize * scale;
    style.Color = {m_Settings.Color.x, m_Settings.Color.y, m_Settings.Color.z, m_Settings.Color.w};
    style.ShadowColor = {m_Settings.ShadowColor.x, m_Settings.ShadowColor.y, m_Settings.ShadowColor.z, m_Settings.ShadowColor.w};
    style.ShadowOffset = {m_Settings.ShadowOffset * scale, m_Settings.ShadowOffset * scale};
    if (FAILED(text->SetFont(style))) return false;

    const std::wstring label = m_Label + std::to_wstring(health) + L" / " + std::to_wstring(maxHealth);
    return SUCCEEDED(text->DrawString(label, {m_Settings.Left * scale, m_Settings.Top * scale}, true));
}
