#include "UI/HUD/GameOverUI.h"

#include <span>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Text/TextRenderer.h"
#include "UI/Elements/GamepadIcons.h"
#include "UI/UiTextData.h"

void GameOverUI::Initialize(const GameOverUISettings& settings)
{
    m_Settings = settings;
}

void GameOverUI::Draw(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts, float scale, bool isRetrySelected) const
{
    TextRenderer* text = renderer.GetTextRenderer();
    if (!text) return;

    const float height = static_cast<float>(renderer.GetHeight());
    const float width = static_cast<float>(renderer.GetWidth());
    const GameOverUISettings& gameOver = m_Settings;
    TextStyle style;
    style.Alignment = DWRITE_TEXT_ALIGNMENT_CENTER;
    style.Weight = DWRITE_FONT_WEIGHT_BOLD;
    style.Size = gameOver.FontSize * scale;
    style.Color = {gameOver.Color.x, gameOver.Color.y, gameOver.Color.z, gameOver.Color.w};
    if (SUCCEEDED(text->SetFont(style)))
    {
        text->DrawString(texts.GetText(UiTextId::HudGameOver), {0.0f, height * gameOver.TopRatio}, true);
    }

    style.Size = gameOver.ItemFontSize * scale;
    const DirectX::SimpleMath::Color& retryColor = isRetrySelected ? gameOver.SelectedItemColor : gameOver.ItemColor;
    style.Color = {retryColor.x, retryColor.y, retryColor.z, retryColor.w};
    constexpr UiTextId kRetryPrompt = UiTextId::PromptRetry;
    icons.DrawInputPrompts(*text, style, texts, std::span<const UiTextId>(&kRetryPrompt, 1),
        {0.0f, height * gameOver.ItemTopRatio}, {width, style.Size}, true);

    const DirectX::SimpleMath::Color& resultColor = isRetrySelected ? gameOver.ItemColor : gameOver.SelectedItemColor;
    style.Color = {resultColor.x, resultColor.y, resultColor.z, resultColor.w};
    constexpr UiTextId kResultPrompt = UiTextId::PromptViewResult;
    icons.DrawInputPrompts(*text, style, texts, std::span<const UiTextId>(&kResultPrompt, 1),
        {0.0f, height * (gameOver.ItemTopRatio + gameOver.ItemSpacingRatio)}, {width, style.Size}, true);
}
