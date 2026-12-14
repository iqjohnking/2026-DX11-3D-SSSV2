#include "UI/Title/TitleShowcaseUIManager.h"

#include <algorithm>
#include <random>

#include "Audio/SoundManager.h"
#include "File/JsonData.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Texture.h"
#include "Object/ObjectManager.h"
#include "Resource/ResourceManager.h"
#include "UI/Elements/GamepadIcons.h"
#include "UI/Elements/SpriteUI.h"
#include "UI/UiTextData.h"

using DirectX::SimpleMath::Color;

namespace
{
    // 通常画像の後に、予兆・乱れ・余韻を一組ずつ並べる。
    constexpr int kGroupSize = 3;
    // 導入画像は左上から横に4枚、縦に4段。
    constexpr std::size_t kIntroGrid = 4;

    bool LoadTitleLogo(TitleLogoSettings& settings, std::string& error)
    {
        const std::string path = "assets/settings/title_logo.json";
        try
        {
            const auto data = JsonData::LoadAsset(path);
            JsonData::RequireFormatVersion(data, 1, path);
            JsonData::CheckKeys(data, {"formatVersion", "frames", "widthRatio", "centerYRatio", "openingFadeInSeconds",
                "initialDelayMs", "maxStepMs", "maxBurst", "beforeMs", "peakMs", "afterMs", "gapMs", "idleMs", "intro"}, true, path);
            const auto& intro = JsonData::Object(data, "intro", path);
            const std::string introPath = path + ".intro";
            JsonData::CheckKeys(intro, {"texture", "sound", "frames"}, true, introPath);
            JsonData::Read(intro, "texture", settings.IntroTexture, introPath);
            JsonData::Read(intro, "sound", settings.IntroSound, introPath);
            const auto& sequence = intro.at("frames");
            if (!sequence.is_array() || sequence.size() != kIntroGrid * kIntroGrid)
            {
                JsonData::Fail(introPath + ".frames", "expected 16 frames.");
            }
            settings.IntroFrames.clear();
            for (const auto& frame : sequence)
            {
                const std::string key = introPath + ".frames[" + std::to_string(settings.IntroFrames.size()) + "]";
                JsonData::CheckKeys(frame, {"ms", "sound"}, true, key);
                TitleLogoSettings::IntroFrame entry;
                JsonData::ReadPositive(frame, "ms", entry.Ms, key);
                JsonData::Read(frame, "sound", entry.HasSound, key);
                settings.IntroFrames.push_back(entry);
            }
            const auto& frames = data.at("frames");
            if (!frames.is_array() || frames.size() < 1 + kGroupSize || (frames.size() - 1) % kGroupSize != 0)
            {
                JsonData::Fail(path + ".frames", "expected a normal image followed by groups of three.");
            }
            for (const auto& frame : frames)
            {
                if (!frame.is_string() || frame.get_ref<const std::string&>().empty())
                {
                    JsonData::Fail(path + ".frames", "expected nonempty texture paths.");
                }
            }
            settings.Frames = frames.get<std::vector<std::string>>();
            JsonData::ReadPositive(data, "widthRatio", settings.WidthRatio, path);
            JsonData::ReadPositive(data, "centerYRatio", settings.CenterYRatio, path);
            if (settings.WidthRatio > 1.0f || settings.CenterYRatio >= 1.0f)
            {
                JsonData::Fail(path, "widthRatio and centerYRatio must fit the viewport.");
            }
            JsonData::ReadNonNegative(data, "openingFadeInSeconds", settings.OpeningFadeInSeconds, path);
            JsonData::ReadNonNegative(data, "initialDelayMs", settings.InitialDelayMs, path);
            JsonData::ReadPositive(data, "maxStepMs", settings.MaxStepMs, path);
            JsonData::Read(data, "maxBurst", settings.MaxBurst, path);
            if (settings.MaxBurst < 1) JsonData::Fail(path + ".maxBurst", "must be positive.");
            const auto readRange = [&](const char* key, TitleLogoSettings::Range& range)
            {
                const auto& value = JsonData::Object(data, key, path);
                const std::string context = path + "." + key;
                JsonData::CheckKeys(value, {"min", "max"}, true, context);
                JsonData::ReadPositive(value, "min", range.Min, context);
                JsonData::ReadPositive(value, "max", range.Max, context);
                if (range.Min > range.Max) JsonData::Fail(context, "min exceeds max.");
            };
            readRange("beforeMs", settings.BeforeMs);
            readRange("peakMs", settings.PeakMs);
            readRange("afterMs", settings.AfterMs);
            readRange("gapMs", settings.GapMs);
            readRange("idleMs", settings.IdleMs);
            return true;
        }
        catch (const std::exception& exception)
        {
            error = exception.what();
            return false;
        }
    }
}

// ===== 準備 =====

bool TitleShowcaseUIManager::PreloadLogo(const std::atomic_bool& cancelled, std::string& error)
{
    if (!LoadTitleLogo(m_Logo, error)) return false;
    const auto resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "Title logo resources are unavailable.";
        return false;
    }
    if (!resources->LoadTexture(m_Logo.IntroTexture, error)) return false;
    m_Frames.clear();
    for (const std::string& path : m_Logo.Frames)
    {
        if (cancelled.load()) return false;
        const auto texture = resources->LoadTexture(path, error);
        if (!texture) return false;
        if (!m_Frames.empty() && (texture->GetWidth() != m_Frames.front()->GetWidth() || texture->GetHeight() != m_Frames.front()->GetHeight()))
        {
            error = path + ": title logo frames must have identical dimensions.";
            return false;
        }
        m_Frames.push_back(texture);
    }
    return true;
}

bool TitleShowcaseUIManager::InitializeLogo(std::string& error)
{
    if (m_Frames.empty())
    {
        error = "Title logo was not preloaded.";
        return false;
    }
    const auto sounds = SoundManager::GetInstance();
    if (!sounds || !sounds->HasSound(m_Logo.IntroSound))
    {
        error = "assets/settings/title_logo.json.intro.sound: unknown sound " + m_Logo.IntroSound;
        return false;
    }
    m_Intro = std::make_shared<SpriteUI>();
    if (!m_Intro->Initialize(m_Logo.IntroTexture, error)) return false;
    m_Intro->SetPivot({0.0f, 0.0f});
    m_IntroIndex = 0;
    m_IntroElapsedMs = 0.0f;
    m_HasPlayedIntroSound = false;
    m_WaitMs = m_Logo.InitialDelayMs;
    return Initialize(m_Logo.Frames.front(), m_Logo.OpeningFadeInSeconds, error);
}

bool TitleShowcaseUIManager::Initialize(const std::string& overlayTexture, float openingFadeInSeconds, std::string& error)
{
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    const std::shared_ptr<ObjectManager> objects = ObjectManager::GetInstance();
    if (!resources || !renderer || !objects)
    {
        error = "Title UI resources, renderer or object manager are unavailable.";
        return false;
    }

    const auto texture = m_Frames.empty() ? resources->LoadTexture(overlayTexture, error) : m_Frames.front();
    if (!texture) return false;

    const std::shared_ptr<SpriteUI> overlay = std::make_shared<SpriteUI>();
    if (!overlay->Initialize(texture, error) || !overlay->SetPivot({0.0f, 0.0f})) return false;

    m_OverlayAspectRatio = static_cast<float>(texture->GetWidth()) / static_cast<float>(texture->GetHeight());
    if (!Layout(*overlay, static_cast<float>(renderer->GetWidth()), static_cast<float>(renderer->GetHeight())))
    {
        error = "Title overlay size is invalid.";
        return false;
    }
    if (!m_OpeningOverlay.Initialize(error)) return false;

    // タイトル画像は UI レイヤーで、暗幕と案内より先に描く。
    objects->Add(overlay);
    m_TitleOverlay = overlay;
    m_OpeningFadeInSeconds = openingFadeInSeconds;
    m_OpeningElapsedSeconds = 0.0f;
    return true;
}

// ===== 毎フレーム =====

void TitleShowcaseUIManager::Update(float realDeltaTime)
{
    if (IsIntroPlaying())
    {
        // 短いコマも一度は表示し、音はそのコマに入ったときだけ鳴らす。
        m_IntroElapsedMs += std::min(realDeltaTime * 1000.0f, m_Logo.MaxStepMs);
        if (m_IntroElapsedMs >= m_Logo.IntroFrames[m_IntroIndex].Ms)
        {
            m_IntroElapsedMs -= m_Logo.IntroFrames[m_IntroIndex].Ms;
            ++m_IntroIndex;
            m_HasPlayedIntroSound = false;
        }
        if (IsIntroPlaying())
        {
            if (!m_HasPlayedIntroSound && m_Logo.IntroFrames[m_IntroIndex].HasSound)
            {
                if (const auto sounds = SoundManager::GetInstance())
                {
                    sounds->PlayOneShot(m_Logo.IntroSound);
                }
                m_HasPlayedIntroSound = true;
            }
            return;
        }
    }
    m_OpeningElapsedSeconds = std::min(m_OpeningElapsedSeconds + realDeltaTime, m_OpeningFadeInSeconds);
    const std::shared_ptr<SpriteUI> overlay = m_TitleOverlay.lock();
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (overlay && renderer)
    {
        Layout(*overlay, static_cast<float>(renderer->GetWidth()), static_cast<float>(renderer->GetHeight()));
        if (m_Frames.empty()) return;

        // 遅いフレームでも三段階の画像を飛ばさない。
        m_WaitMs -= std::min(realDeltaTime * 1000.0f, m_Logo.MaxStepMs);
        if (m_WaitMs <= 0.0f)
        {
            AdvanceLogo();
            overlay->SetTexture(m_Frames[m_Frame]);
        }
    }
}

void TitleShowcaseUIManager::Draw(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts)
{
    if (IsIntroPlaying() && m_Intro)
    {
        const float width = static_cast<float>(renderer.GetWidth());
        const float height = static_cast<float>(renderer.GetHeight());
        m_OpeningOverlay.Begin();
        m_OpeningOverlay.AddRect(0.0f, 0.0f, width, height, Color(0.0f, 0.0f, 0.0f, 1.0f));
        m_OpeningOverlay.Draw(renderer);
        constexpr float kCell = 1.0f / kIntroGrid;
        const float u = static_cast<float>(m_IntroIndex % kIntroGrid) * kCell;
        const float v = static_cast<float>(m_IntroIndex / kIntroGrid) * kCell;
        m_Intro->SetUV({u, v}, {kCell, kCell});
        m_Intro->FitToViewport(width, height, 16.0f / 9.0f);
        m_Intro->Draw();
        return;
    }
    float visibility = 1.0f;
    if (m_OpeningElapsedSeconds < m_OpeningFadeInSeconds)
    {
        // 操作案内と暗幕は同じ進み具合で切り替える。
        const float progress = m_OpeningElapsedSeconds / m_OpeningFadeInSeconds;
        visibility = progress * progress * (3.0f - 2.0f * progress);
        const float width = static_cast<float>(renderer.GetWidth());
        const float height = static_cast<float>(renderer.GetHeight());
        m_OpeningOverlay.Begin();
        m_OpeningOverlay.AddRect(0.0f, 0.0f, width, height, Color(0.0f, 0.0f, 0.0f, 1.0f - visibility));
        m_OpeningOverlay.Draw(renderer);
    }
    icons.DrawInputScreenPrompt(renderer, texts, UiTextId::PromptStart, visibility);
}

// ===== 細部 =====

bool TitleShowcaseUIManager::Layout(SpriteUI& overlay, float width, float height) const
{
    if (m_Frames.empty()) return overlay.FitToViewport(width, height, m_OverlayAspectRatio);

    const float centerY = height * m_Logo.CenterYRatio;
    const float maxHeight = 2.0f * std::min(centerY, height - centerY);
    const float logoWidth = std::min(width * m_Logo.WidthRatio, maxHeight * m_OverlayAspectRatio);
    const float logoHeight = logoWidth / m_OverlayAspectRatio;
    if (!overlay.SetSize({logoWidth, logoHeight})) return false;
    overlay.SetWorldPosition({(width - logoWidth) * 0.5f, centerY - logoHeight * 0.5f, 0.0f});
    return true;
}

void TitleShowcaseUIManager::AdvanceLogo()
{
    static std::mt19937 s_Random(std::random_device{}());
    const auto duration = [](const TitleLogoSettings::Range& range)
    {
        return std::uniform_real_distribution<float>(range.Min, range.Max)(s_Random);
    };

    if (m_Frame == 0)
    {
        const int groups = static_cast<int>((m_Frames.size() - 1) / kGroupSize);
        int group;
        do
        {
            group = std::uniform_int_distribution<int>(0, groups - 1)(s_Random);
        } while (groups > 1 && group == m_LastGroup);
        m_LastGroup = group;
        if (m_Remaining == 0)
        {
            m_Remaining = std::uniform_int_distribution<int>(1, m_Logo.MaxBurst)(s_Random);
        }
        m_Frame = 1 + group * kGroupSize;
        m_WaitMs = duration(m_Logo.BeforeMs);
    }
    else if (m_Frame % kGroupSize == 1)
    {
        ++m_Frame;
        m_WaitMs = duration(m_Logo.PeakMs);
    }
    else if (m_Frame % kGroupSize == 2)
    {
        ++m_Frame;
        m_WaitMs = duration(m_Logo.AfterMs);
    }
    else
    {
        m_Frame = 0;
        --m_Remaining;
        m_WaitMs = duration(m_Remaining > 0 ? m_Logo.GapMs : m_Logo.IdleMs);
    }
}
