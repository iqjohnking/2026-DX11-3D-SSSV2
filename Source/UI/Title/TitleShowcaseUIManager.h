#pragma once

#include <memory>
#include <string>

#include "Graphics/UI/PauseMenuRenderer.h"

class GamepadIcons;
class Renderer;
class SpriteUI;
struct UiTextData;

/// タイトル展示の画像、開幕の暗幕、開始操作の案内をまとめて扱う。
class TitleShowcaseUIManager final
{
public:
    bool Initialize(const std::string& overlayTexture, float openingFadeInSeconds, std::string& error);
    void Update(float realDeltaTime);
    void Draw(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts);

private:
    std::weak_ptr<SpriteUI> m_TitleOverlay;
    PauseMenuRenderer m_OpeningOverlay;
    float m_OverlayAspectRatio = 1.0f;
    float m_OpeningFadeInSeconds = 0.0f;
    float m_OpeningElapsedSeconds = 0.0f;
};
