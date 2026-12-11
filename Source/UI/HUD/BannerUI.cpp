#include "UI/HUD/BannerUI.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ColorSpace.h"
#include "Graphics/Material/Texture.h"
#include "Resource/ResourceManager.h"

using DirectX::SimpleMath::Color;

namespace
{
    // 整数から 0〜1 の値を作る。同じ入力なら同じ値なので、雑訊の線は置き直すまで動かない。
    float Hash01(std::uint32_t value)
    {
        value ^= value >> 16;
        value *= 0x7feb352du;
        value ^= value >> 15;
        value *= 0x846ca68bu;
        value ^= value >> 16;
        return static_cast<float>(value & 0xFFFFFFu) / static_cast<float>(0x1000000u);
    }
}

bool BannerUI::Initialize(const std::map<std::string, BannerUISettings>& settings, std::string& error)
{
    std::shared_ptr<Texture> white = std::make_shared<Texture>();
    if (!white->CreateWhite())
    {
        error = "Cannot create banner texture.";
        return false;
    }
    if (!m_Sprite.Initialize(white, error)) return false;
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    std::map<std::string, Banner, std::less<>> banners;
    for (const auto& [name, banner] : settings)
    {
        Banner& loaded = banners[name];
        loaded.Settings = banner;
        for (const std::string& path : banner.Letters)
        {
            std::shared_ptr<const Texture> texture = resources->LoadTexture(path, error);
            if (!texture || texture->GetWidth() <= 0 || texture->GetHeight() <= 0)
            {
                error = "game_ui.json.banners." + name + ".letters: cannot load " + path + "\n" + error;
                return false;
            }
            loaded.Letters.push_back(std::move(texture));
        }
    }
    m_White = std::move(white);
    m_Banners = std::move(banners);
    return true;
}

void BannerUI::Draw(Renderer& renderer, std::string_view name, float elapsed, float scale)
{
    const auto found = m_Banners.find(name);
    if (found == m_Banners.end() || elapsed < 0.0f) return;
    const BannerUISettings& settings = found->second.Settings;
    const std::vector<std::shared_ptr<const Texture>>& letters = found->second.Letters;

    const float width = static_cast<float>(renderer.GetWidth());
    const float height = static_cast<float>(renderer.GetHeight());
    const float centerY = height * settings.CenterRatio;
    const float letterHeight = settings.LetterHeight * scale;
    std::vector<float> widths;
    float total = settings.LetterSpacing * scale * static_cast<float>(letters.size() - 1);
    for (const std::shared_ptr<const Texture>& letter : letters)
    {
        widths.push_back(letterHeight * static_cast<float>(letter->GetWidth()) / static_cast<float>(letter->GetHeight()));
        total += widths.back();
    }
    const auto drawBand = [&](float alpha)
    {
        if (alpha <= 0.0f || settings.BandHeightRatio <= 0.0f) return;
        Color color = ColorSpace::SrgbToLinear(settings.BandColor);
        color.w *= alpha;
        DrawRect(m_White, width * 0.5f, centerY, width, height * settings.BandHeightRatio, color);
    };

    if (settings.Type == BannerUISettings::Style::Burst)
    {
        const float fade = std::clamp((elapsed - settings.HoldSeconds) / settings.FadeSeconds, 0.0f, 1.0f);
        // 前の字卡の帯を引き継ぐため、帯は最初から出し、本体と一緒に消す。
        drawBand(1.0f - fade);
        // 語全体を画面中央から size 倍に広げて描く。
        const auto drawWord = [&](float size, float alpha)
        {
            float left = (width - total * size) * 0.5f;
            for (std::size_t index = 0; index < letters.size(); ++index)
            {
                DrawRect(letters[index], left + widths[index] * size * 0.5f, centerY, widths[index] * size, letterHeight * size, {1.0f, 1.0f, 1.0f, alpha});
                left += (widths[index] + settings.LetterSpacing * scale) * size;
            }
        };
        // 残影は本体より奥に描く。出た瞬間に大きく広がり、終わりは緩やかにする。
        for (int index = 0; index < settings.EchoCount; ++index)
        {
            const float progress = (elapsed - settings.EchoInterval * static_cast<float>(index)) / settings.EchoSeconds;
            if (progress < 0.0f || progress >= 1.0f) continue;
            const float eased = 1.0f - (1.0f - progress) * (1.0f - progress);
            drawWord(std::lerp(1.0f, settings.EchoScale, eased), settings.EchoAlpha * (1.0f - progress));
        }
        if (fade < 1.0f)
        {
            drawWord(std::lerp(1.0f, settings.EchoScale, 1.0f - (1.0f - fade) * (1.0f - fade)), 1.0f - fade);
        }
        return;
    }
    const float enterEnd = settings.LetterDelay * static_cast<float>(letters.size() - 1) + settings.EnterSeconds;
    const float exitStart = enterEnd + settings.HoldSeconds;
    const float exitEnd = exitStart + settings.ExitSeconds;
    const float bandEnd = exitEnd + settings.BandLingerSeconds;

    // 帯は出始めに淡く現れ、字母が流れ去って少し後に消える。
    drawBand(std::min(std::clamp(elapsed / settings.BandFadeSeconds, 0.0f, 1.0f),
        std::clamp(1.0f - (elapsed - bandEnd) / settings.BandFadeSeconds, 0.0f, 1.0f)));

    if (elapsed < exitEnd)
    {
        const float exitProgress = std::clamp((elapsed - exitStart) / settings.ExitSeconds, 0.0f, 1.0f);
        const float exitOffset = settings.ExitDistance * scale * exitProgress * exitProgress;
        float left = (width - total) * 0.5f;
        for (std::size_t index = 0; index < letters.size(); ++index)
        {
            const float local = elapsed - settings.LetterDelay * static_cast<float>(index);
            if (local >= 0.0f)
            {
                // 後の字母ほど遠くから入り、減速しながら止まる位置へ寄る。
                const float remaining = 1.0f - std::clamp(local / settings.EnterSeconds, 0.0f, 1.0f);
                const float enterOffset = remaining * remaining * remaining *
                    (settings.EnterDistance + settings.EnterSpread * static_cast<float>(index)) * scale;
                DrawRect(letters[index], left + widths[index] * 0.5f + enterOffset - exitOffset, centerY, widths[index], letterHeight,
                    {1.0f, 1.0f, 1.0f, 1.0f});
            }
            left += widths[index] + settings.LetterSpacing * scale;
        }
    }

    if (elapsed < settings.NoiseSeconds)
    {
        Color color = ColorSpace::SrgbToLinear(settings.NoiseColor);
        color.w *= 1.0f - elapsed / settings.NoiseSeconds;
        const std::uint32_t frame = static_cast<std::uint32_t>(elapsed * settings.NoiseRate);
        for (int index = 0; index < settings.NoiseCount; ++index)
        {
            const std::uint32_t seed = frame * 1973u + static_cast<std::uint32_t>(index) * 9277u;
            const float length = std::lerp(settings.NoiseMinLength, settings.NoiseMaxLength, Hash01(seed + 26699u)) * scale;
            DrawRect(m_White, Hash01(seed) * width, Hash01(seed + 13331u) * height, length, settings.NoiseThickness * scale, color);
        }
    }
}

void BannerUI::DrawRect(const std::shared_ptr<const Texture>& texture, float x, float y, float width, float height, const Color& color)
{
    m_Sprite.SetTexture(texture);
    if (!m_Sprite.SetSize({width, height}) || !m_Sprite.SetColor(color)) return;
    m_Sprite.SetWorldPosition({x, y, 0.0f});
    m_Sprite.Draw();
}
