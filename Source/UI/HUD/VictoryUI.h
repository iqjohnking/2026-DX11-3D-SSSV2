#pragma once

#include "UI/HUD/GameUISettings.h"

class Renderer;
class GamepadIcons;
struct UiTextData;

/// 勝利の見出しを描き、確認受付中だけ操作案内を重ねる。
class VictoryUI final
{
public:
    void Initialize(const VictoryUISettings& settings);
    void Draw(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts, float scale, bool isConfirmVisible) const;

private:
    VictoryUISettings m_Settings;
};
