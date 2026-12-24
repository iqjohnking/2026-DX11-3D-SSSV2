#pragma once

#include <optional>
#include <string>

#include "UI/Elements/RingGaugeUI.h"
#include "UI/Elements/SpriteUI.h"
#include "UI/HUD/GameUISettings.h"

class Renderer;
class GamepadIcons;
struct UiTextData;

/// 演出中に右下へ出す長押しの提示と、飛ばす時の暗転を描く。進み具合は CutsceneSkipController が持つ。
class CutsceneSkipUI final
{
public:
    bool Initialize(const CutsceneSkipUISettings& settings, std::string& error);
    /// スキップできない演出では、押してからの deniedElapsed が設定時間に達するまで、操作アイコンと × 印を揺らして表示する。
    void DrawPrompt(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts, float scale,
        std::optional<float> promptElapsed, bool isSkipAllowed, float holdProgress, std::optional<float> deniedElapsed);
    void DrawFade(Renderer& renderer, float alpha);

private:
    CutsceneSkipUISettings m_Settings;
    RingGaugeUI m_Ring;
    SpriteUI m_Cross;
    SpriteUI m_Fade;
};
