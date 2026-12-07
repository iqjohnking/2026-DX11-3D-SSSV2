#pragma once

#include "UI/HUD/GameUISettings.h"

class Renderer;
class GamepadIcons;
struct UiTextData;

/// ゲームオーバー時の文と、再試行またはリザルトへ進む選択肢を描く。操作の確定は場面側が行う。
class GameOverUI final
{
public:
    void Initialize(const GameOverUISettings& settings);
    void Draw(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts, float scale, bool isRetrySelected) const;

private:
    GameOverUISettings m_Settings;
};
