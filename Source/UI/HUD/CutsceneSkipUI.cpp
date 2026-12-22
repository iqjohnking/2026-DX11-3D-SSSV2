#include "UI/HUD/CutsceneSkipUI.h"

#include <algorithm>
#include <cmath>
#include <memory>

#include <DirectXMath.h>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ColorSpace.h"
#include "Graphics/Material/Texture.h"
#include "Graphics/Text/TextRenderer.h"
#include "UI/Elements/GamepadIcons.h"
#include "UI/UiTextData.h"

using DirectX::SimpleMath::Color;
using DirectX::SimpleMath::Vector2;

bool CutsceneSkipUI::Initialize(const CutsceneSkipUISettings& settings, std::string& error)
{
    std::shared_ptr<Texture> white = std::make_shared<Texture>();
    if (!white->CreateWhite())
    {
        error = "Cannot create cutscene fade texture.";
        return false;
    }
    if (!m_Ring.Initialize(error) || !m_Cross.Initialize(settings.CrossTexture, error) ||
        !m_Fade.Initialize(white, error)) return false;

    m_Settings = settings;
    return true;
}

void CutsceneSkipUI::DrawPrompt(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts, float scale,
    std::optional<float> promptElapsed, bool isSkipAllowed, float holdProgress, std::optional<float> deniedElapsed)
{
    const CutsceneSkipUISettings& settings = m_Settings;
    Vector2 center{static_cast<float>(renderer.GetWidth()) - settings.Right * scale,
        static_cast<float>(renderer.GetHeight()) - settings.Bottom * scale};
    if (!isSkipAllowed)
    {
        // 飛ばせない時は文字と輪を出さず、X を重ねた操作アイコンを減衰させながら横に揺らす。
        if (!deniedElapsed || *deniedElapsed >= settings.ShakeSeconds) return;
        const float decay = 1.0f - *deniedElapsed / settings.ShakeSeconds;
        center.x += std::sin(DirectX::XM_2PI * settings.ShakeFrequency * *deniedElapsed) * settings.ShakeDistance * decay * scale;
        icons.DrawInput("cutsceneSkip", center, settings.IconSize * scale, decay);
        const float size = settings.CrossSize * scale;
        Color color = ColorSpace::SrgbToLinear(settings.CrossColor);
        color.w *= decay;
        if (!m_Cross.SetSize({size, size}) || !m_Cross.SetColor(color)) return;
        m_Cross.SetWorldPosition({center.x, center.y, 0.0f});
        m_Cross.Draw();
        return;
    }
    if (!promptElapsed) return;
    const float fadeElapsed = *promptElapsed - settings.PromptSeconds;
    const float opacity = std::clamp(1.0f - fadeElapsed / settings.PromptFadeSeconds, 0.0f, 1.0f);
    if (opacity <= 0.0f) return;

    icons.DrawInput("cutsceneSkip", center, settings.IconSize * scale, opacity);
    // 薄い輪の上に、長押しの割合だけ明るい輪を重ねる。
    Color ringColor = ColorSpace::SrgbToLinear(settings.RingColor);
    ringColor.w *= opacity;
    Color emptyColor = ringColor;
    emptyColor.w *= settings.RingEmptyOpacity;
    m_Ring.Draw(center, settings.RingRadius * scale, settings.RingThickness * scale, 1.0f, emptyColor);
    m_Ring.Draw(center, settings.RingRadius * scale, settings.RingThickness * scale, holdProgress, ringColor);

    TextRenderer* text = renderer.GetTextRenderer();
    if (!text) return;
    TextStyle style;
    style.Size = settings.FontSize * scale;
    style.Alignment = DWRITE_TEXT_ALIGNMENT_TRAILING;
    style.Color = D2D1::ColorF(settings.TextColor.x, settings.TextColor.y, settings.TextColor.z, settings.TextColor.w * opacity);
    style.ShadowColor.a *= opacity;
    if (FAILED(text->SetFont(style))) return;
    const float right = std::max(0.0f, center.x - settings.TextGap * scale);
    text->DrawStringInBox(texts.GetText(UiTextId::PromptHoldToSkip), {0.0f, center.y - style.Size}, {right, style.Size * 2.0f}, true);
}

void CutsceneSkipUI::DrawFade(Renderer& renderer, float alpha)
{
    const float width = static_cast<float>(renderer.GetWidth());
    const float height = static_cast<float>(renderer.GetHeight());
    if (!m_Fade.SetSize({width, height}) || !m_Fade.SetColor({0.0f, 0.0f, 0.0f, std::clamp(alpha, 0.0f, 1.0f)})) return;
    m_Fade.SetWorldPosition({width * 0.5f, height * 0.5f, 0.0f});
    m_Fade.Draw();
}
