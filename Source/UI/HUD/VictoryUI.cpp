#include "UI/HUD/VictoryUI.h"

#include <span>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Text/TextRenderer.h"
#include "UI/Elements/GamepadIcons.h"
#include "UI/UiTextData.h"

void VictoryUI::Initialize(const VictoryUISettings& settings)
{
    m_Settings = settings;
}

void VictoryUI::Draw(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts, float scale, bool isConfirmVisible) const
{
    TextRenderer* text = renderer.GetTextRenderer();
    if (!text) return;

    TextStyle style;
    style.Alignment = DWRITE_TEXT_ALIGNMENT_CENTER;
    style.Weight = DWRITE_FONT_WEIGHT_BOLD;
    style.Size = m_Settings.FontSize * scale;
    style.Color = {m_Settings.Color.x, m_Settings.Color.y, m_Settings.Color.z, m_Settings.Color.w};
    if (SUCCEEDED(text->SetFont(style)))
    {
        text->DrawString(texts.GetText(UiTextId::HudVictory), {0.0f, renderer.GetHeight() * m_Settings.TopRatio}, true);
    }
    if (isConfirmVisible)
    {
        style.Size = m_Settings.ConfirmFontSize * scale;
        constexpr UiTextId kPrompt = UiTextId::PromptViewResult;
        icons.DrawInputPrompts(*text, style, texts, std::span<const UiTextId>(&kPrompt, 1),
            {0.0f, renderer.GetHeight() * m_Settings.ConfirmTopRatio},
            {static_cast<float>(renderer.GetWidth()), style.Size}, true);
    }
}
