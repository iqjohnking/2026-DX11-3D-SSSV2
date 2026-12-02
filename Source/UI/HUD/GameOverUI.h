#pragma once

#include "UI/HUD/GameUISettings.h"

class Renderer;
class GamepadIcons;
struct UiTextData;

class GameOverUI final
{
public:
    void Initialize(const GameOverUISettings& settings);
    void Draw(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts, float scale, bool isRetrySelected) const;

private:
    GameOverUISettings m_Settings;
};
