#pragma once

#include <string>
#include <vector>
#include <SimpleMath.h>
#include "UI/Pause/PauseMenuDefinition.h"
#include "Graphics/UI/PauseMenuRenderer.h"

class Renderer;
class TextRenderer;
class GamepadIcons;

enum class PauseMenuScreen { Closed, MainMenu, Options, PhotoMode, ConfirmTitle, ConfirmResetItem, ConfirmResetPage };

// 描画に必要な選択状態だけを渡す。操作の判断は PauseMenu が行う。
struct PauseMenuViewState
{
    PauseMenuScreen Screen = PauseMenuScreen::Closed;
    PreferencePage Page = PreferencePage::Camera;
    int SelectedMain = 0;
    int SelectedOption = 0;
    int AuthoredShadowQuality = 0;
    int MaxResolution = 0;
    bool IsConfirmYes = false;
    bool IsHudVisible = true;
    std::string Message;
    std::vector<const PreferenceOption*> PageOptions;
};

// メニューの配置と描画。状態を変更せず、PauseMenu から読み取り専用で受け取る。
// 色塊(帯・斜め帯・背景)の位置と色はここで決め、m_Quads へ頂点として積む。
// 色塊の上に操作アイコンを描く。文字は TextRenderer へ提出する。
class PauseMenuView final
{
public:
    bool Initialize(std::string& error);
    void Draw(Renderer& renderer, const PauseMenuDefinition& definition, const PauseMenuViewState& state,
        const PlayerPreferencesData& preferences, const UiTextData& texts, GamepadIcons& icons);

private:
    struct DrawContext;
    void Band(const DrawContext& c, float left, float top, float width, float height, const DirectX::SimpleMath::Color& color);
    void Text(const DrawContext& c, const wchar_t* label, float left, float top, float width, float height,
        const DirectX::SimpleMath::Color& color, bool isCentered = false);
    void DrawPrompts(const DrawContext& c, GamepadIcons& icons);
    void DrawMain(const DrawContext& c);
    void DrawOptions(const DrawContext& c);
    void DrawChoiceRow(const DrawContext& c, const PreferenceBinding& binding, float controlLeft, float controlTop,
        float controlWidth, float controlHeight, float value);
    void DrawConfirmation(const DrawContext& c);
    // 色塊の頂点を溜めて 1 回の Draw でまとめて描く。
    PauseMenuRenderer m_Quads;
};
