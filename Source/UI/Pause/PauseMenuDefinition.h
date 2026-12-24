#pragma once

#include "Camera/FreeCameraController.h"
#include "Core/Preferences/PlayerPreferences.h"
#include <SimpleMath.h>

/// 画面サイズに対する比率、文字サイズ、配色。調整値は設定ファイルだけに置く。
struct PauseMenuStyle
{
    float ReferenceHeight = 0.0f;
    float FontSize = 0.0f;
    float TitleLeft = 0.0f;
    float TitleTop = 0.0f;
    float HeaderBottom = 0.0f;
    float FooterTop = 0.0f;
    float MainTop = 0.0f;
    float MainPitch = 0.0f;
    float MainHeight = 0.0f;
    float MainLeft = 0.0f;
    float MainDiagonal = 0.0f;
    float MainInset = 0.0f;
    float MainWidth = 0.0f;
    float OptionTop = 0.0f;
    float OptionPitch = 0.0f;
    // 操作ページは行が多いので、行と見出しの間隔を詰める。
    float ControlsPitch = 0.0f;
    // 操作ページは表なので、名前と割り当ての列を中央へ寄せ、斜めの帯を ControlsRibbonSeconds かけて縦に直す。
    float ControlsLeft = 0.0f;
    float ControlsCellOffset = 0.0f;
    float ControlsRibbonLeft = 0.0f;
    float ControlsRibbonWidth = 0.0f;
    float ControlsRibbonSeconds = 0.0f;
    float OptionHeight = 0.0f;
    float OptionLeft = 0.0f;
    float OptionDiagonal = 0.0f;
    float OptionInset = 0.0f;
    float ControlOffset = 0.0f;
    float ToggleWidth = 0.0f;
    float ChoiceWidth = 0.0f;
    float SliderWidth = 0.0f;
    float SliderValueGap = 0.0f;
    float SliderValueWidth = 0.0f;
    float RowPadding = 0.0f;
    float ControlTopInset = 0.0f;
    float ControlHeight = 0.0f;
    float FocusTopInset = 0.0f;
    float FocusHeightExtra = 0.0f;
    float BandSlope = 0.0f;
    float TabLeft = 0.0f;
    float TabPitch = 0.0f;
    float TabWidth = 0.0f;
    float TabTop = 0.0f;
    float TabHeight = 0.0f;
    float LabelInset = 0.0f;
    float TextTopInset = 0.0f;
    float FooterTextTop = 0.0f;
    float FooterTextHeight = 0.0f;
    float TitleWidth = 0.0f;
    float TitleHeight = 0.0f;
    float RibbonTopLeftX = 0.0f;
    float RibbonTopLeftY = 0.0f;
    float RibbonTopRightX = 0.0f;
    float RibbonTopRightY = 0.0f;
    float RibbonBottomRightX = 0.0f;
    float RibbonBottomRightY = 0.0f;
    float RibbonBottomLeftX = 0.0f;
    float RibbonBottomLeftY = 0.0f;
    float ConfirmLeft = 0.0f;
    float ConfirmTop = 0.0f;
    float ConfirmWidth = 0.0f;
    float ConfirmHeight = 0.0f;
    float ConfirmButtonTop = 0.0f;
    float ConfirmButtonLeft = 0.0f;
    float ConfirmButtonWidth = 0.0f;
    float ConfirmButtonPitch = 0.0f;
    float ConfirmButtonHeight = 0.0f;
    float ConfirmTextTop = 0.0f;
    float ConfirmTextHeight = 0.0f;
    float ChoiceGap = 0.0f;
    float ChoiceTextPadding = 0.0f;
    float SliderTrackHeight = 0.0f;
    float SliderHandleWidth = 0.0f;
    float MainFocusLeftExtra = 0.0f;
    float MainFocusWidthExtra = 0.0f;
    float ConfirmFocusLeftExtra = 0.0f;
    float ConfirmFocusWidthExtra = 0.0f;
    float PhotoTitleLeft = 0.0f;
    float PhotoTitleTop = 0.0f;
    float PhotoTitleWidth = 0.0f;
    float MessageTop = 0.0f;
    float MessageHeight = 0.0f;
    DirectX::SimpleMath::Color Overlay{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color Bars{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color Unselected{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color Selected{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color Focus{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color Ribbon{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color Confirmation{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color Text{0.0f, 0.0f, 0.0f, 0.0f};
    DirectX::SimpleMath::Color SelectedText{0.0f, 0.0f, 0.0f, 0.0f};
};
/// 一時停止メニューの描画設定、調整項目と写真モードの設定をまとめる。
struct PauseMenuDefinition
{
    float BgmDucking = 0.0f;
    int FocusRow = 0;
    PauseMenuStyle Style{};
    FreeCameraControllerSettings PhotoCamera{0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, false, true};
    std::vector<PreferenceOption> Options;
};
enum class PauseMenuMainAction { Photo, Options, Resume, Title };
/// 一時停止メニューの行に対応する操作と表示名。
struct PauseMenuMainItem
{
    UiTextId LabelId;
    PauseMenuMainAction Action;
};
// 表示順の定義。メニューの操作と描画が同じ表を参照する。
inline constexpr PauseMenuMainItem kPauseMenuMainItems[] =
{
    {UiTextId::PausePhoto, PauseMenuMainAction::Photo},
    {UiTextId::PauseOptions, PauseMenuMainAction::Options},
    {UiTextId::PauseResume, PauseMenuMainAction::Resume},
    {UiTextId::PauseReturnToTitle, PauseMenuMainAction::Title},
};
/// 一時停止メニューの定義を設定ファイルから読み込む。
namespace PauseMenuDataLoader
{
    constexpr const char* kPath = "assets/settings/pause_menu.json";
    bool Load(PauseMenuDefinition& outDefinition, std::string& error);
}
