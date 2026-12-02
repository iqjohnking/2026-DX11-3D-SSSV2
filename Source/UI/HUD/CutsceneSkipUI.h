#pragma once

#include <optional>
#include <string>

#include "UI/Elements/SpriteUI.h"
#include "UI/HUD/GameUISettings.h"

class Renderer;
class GamepadIcons;
struct UiTextData;

// 演出中に右下へ出す長押しの提示と、飛ばす時の暗転を描く。進み具合は GameScene が持つ。
class CutsceneSkipUI final
{
public:
    bool Initialize(const CutsceneSkipUISettings& settings, std::string& error);
    // deniedElapsed は飛ばせない演出で押してからの秒数。値がある間は X 付きで揺らす。
    void DrawPrompt(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts, float scale,
        std::optional<float> promptElapsed, bool isSkipAllowed, float holdProgress, std::optional<float> deniedElapsed);
    void DrawFade(Renderer& renderer, float alpha);

private:
    CutsceneSkipUISettings m_Settings;
    SpriteUI m_Dot;
    SpriteUI m_Cross;
    SpriteUI m_Fade;
};
