#pragma once

#include <atomic>
#include <memory>
#include <vector>
#include <string>

#include "Graphics/UI/PauseMenuRenderer.h"

class GamepadIcons;
class Renderer;
class SpriteUI;
class Texture;

struct TitleLogoSettings
{
    struct Range
    {
        float Min = 0.0f;
        float Max = 0.0f;
    };
    struct IntroFrame
    {
        float Ms = 0.0f;
        bool HasSound = false;
    };
    std::string IntroTexture;
    std::string IntroSound;
    std::vector<IntroFrame> IntroFrames;
    std::vector<std::string> Frames;
    float WidthRatio = 1.0f;
    float CenterYRatio = 0.0f;
    float OpeningFadeInSeconds = 0.0f;
    float InitialDelayMs = 0.0f;
    float MaxStepMs = 0.0f;
    int MaxBurst = 1;
    Range BeforeMs, PeakMs, AfterMs, GapMs, IdleMs;
};
struct UiTextData;

/// タイトル展示の画像、開幕の暗幕、開始操作の案内をまとめて扱う。
class TitleShowcaseUIManager final
{
public:
    bool PreloadLogo(const std::atomic_bool& cancelled, std::string& error);
    bool InitializeLogo(std::string& error);
    bool IsIntroPlaying() const { return m_IntroIndex < m_Logo.IntroFrames.size(); }
#if defined(_DEBUG)
    void SkipIntro() { m_IntroIndex = m_Logo.IntroFrames.size(); }
#endif
    bool Initialize(const std::string& overlayTexture, float openingFadeInSeconds, std::string& error);
    void Update(float realDeltaTime);
    void Draw(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts);

private:
    bool Layout(SpriteUI& overlay, float width, float height) const;
    void AdvanceLogo();

    TitleLogoSettings m_Logo;
    std::shared_ptr<SpriteUI> m_Intro;
    std::size_t m_IntroIndex = 0;
    float m_IntroElapsedMs = 0.0f;
    bool m_HasPlayedIntroSound = false;
    std::vector<std::shared_ptr<const Texture>> m_Frames;
    std::size_t m_Frame = 0;
    int m_LastGroup = -1;
    int m_Remaining = 0;
    float m_WaitMs = 0.0f;
    std::weak_ptr<SpriteUI> m_TitleOverlay;
    PauseMenuRenderer m_OpeningOverlay;
    float m_OverlayAspectRatio = 1.0f;
    float m_OpeningFadeInSeconds = 0.0f;
    float m_OpeningElapsedSeconds = 0.0f;
};
