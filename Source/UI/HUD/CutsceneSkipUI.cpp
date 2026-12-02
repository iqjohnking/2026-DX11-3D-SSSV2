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
    if (!m_Dot.Initialize(settings.DotTexture, error) || !m_Cross.Initialize(settings.CrossTexture, error) ||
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
        icons.DrawInput("menuConfirm", center, settings.IconSize * scale, decay);
        const float size = settings.CrossSize * scale;
        Color color = ColorSpace::SrgbToLinear(settings.CrossColor);
        color.w *= decay;
        if (!m_Cross.SetSize({size, size}) || !m_Cross.SetColor(color)) return;
        m_Cross.GetTransform().SetPosition({center.x, center.y, 0.0f});
        m_Cross.Draw();
        return;
    }
    if (!promptElapsed) return;
    const float fadeElapsed = *promptElapsed - settings.PromptSeconds;
    const float opacity = std::clamp(1.0f - fadeElapsed / settings.PromptFadeSeconds, 0.0f, 1.0f);
    if (opacity <= 0.0f) return;

    icons.DrawInput("menuConfirm", center, settings.IconSize * scale, opacity);
    // 上から時計回りに点を並べ、長押しの割合だけ明るくする。
    const int litCount = static_cast<int>(std::clamp(holdProgress, 0.0f, 1.0f) * static_cast<float>(settings.RingDotCount));
    const float dotSize = settings.RingDotSize * scale;
    const Color litColor = ColorSpace::SrgbToLinear(settings.RingColor);
    if (m_Dot.SetSize({dotSize, dotSize}))
    {
        for (int index = 0; index < settings.RingDotCount; ++index)
        {
            Color color = litColor;
            color.w *= opacity * (index < litCount ? 1.0f : settings.RingEmptyOpacity);
            if (!m_Dot.SetColor(color)) continue;
            const float angle = DirectX::XM_2PI * static_cast<float>(index) / static_cast<float>(settings.RingDotCount) - DirectX::XM_PIDIV2;
            m_Dot.GetTransform().SetPosition({center.x + std::cos(angle) * settings.RingRadius * scale,
                center.y + std::sin(angle) * settings.RingRadius * scale, 0.0f});
            m_Dot.Draw();
        }
    }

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
    m_Fade.GetTransform().SetPosition({width * 0.5f, height * 0.5f, 0.0f});
    m_Fade.Draw();
}
