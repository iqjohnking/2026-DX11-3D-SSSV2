#pragma once

#include <optional>
#include <string>
#include <vector>
#include <SimpleMath.h>
#include "UI/Pause/PauseMenuDefinition.h"
#include "Graphics/UI/PauseMenuRenderer.h"
#include "UI/UiTextData.h"

class Renderer;
class TextRenderer;
class GamepadIcons;

enum class PauseMenuScreen { Closed, MainMenu, Options, PhotoMode, ConfirmTitle, ConfirmResetItem, ConfirmResetPage };

/// 操作ページで直前の変更の結果を一行で知らせる。
struct PauseControlsNotice
{
    enum class Kind { None, Swapped, Reserved };
    Kind Type = Kind::None;
    RebindableAction SwappedAction = RebindableAction::LightAttack;
};

/// 操作ページで選べる行。RebindableAction の番号の後に、表示だけの移動と視点が続く。
constexpr int kControlsMoveRow = static_cast<int>(RebindableAction::Count);
constexpr int kControlsLookRow = kControlsMoveRow + 1;
constexpr int kControlsRowCount = kControlsLookRow + 1;

/// 描画に必要な選択状態だけを渡す。操作の判断は PauseMenu が行う。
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
    int SelectedColumn = 0;
    bool IsCapturing = false;
    PauseControlsNotice ControlsNotice;
    // 帯の向き。0 は斜め、1 は操作ページの縦。
    float ControlsRibbonProgress = 0.0f;
    std::optional<UiTextId> Message;
    std::vector<const PreferenceOption*> PageOptions;
};

/// 選択状態と設定を借用し、メニューの背景・帯・操作アイコンを描く。文字は TextRenderer へ渡す。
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
    void DrawControls(const DrawContext& c, GamepadIcons& icons, bool isIconPass);
    void DrawChoiceRow(const DrawContext& c, const PreferenceBinding& binding, float controlLeft, float controlTop,
        float controlWidth, float controlHeight, float value);
    void DrawConfirmation(const DrawContext& c);
    // 色塊の頂点を溜めて 1 回の Draw でまとめて描く。
    PauseMenuRenderer m_Quads;
};
