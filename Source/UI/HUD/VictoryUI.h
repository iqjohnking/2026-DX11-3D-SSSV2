#pragma once

#include "UI/HUD/GameUISettings.h"

class Renderer;
class GamepadIcons;
struct UiTextData;

class VictoryUI final
{
public:
    void Initialize(const VictoryUISettings& settings);
    void Draw(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts, float scale, bool isConfirmVisible) const;

private:
    VictoryUISettings m_Settings;
};
