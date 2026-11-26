#include "UI/Pause/PauseMenuView.h"

#include <algorithm>
#include <cmath>

#include "Core/Preferences/PlayerPreferences.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Text/TextRenderer.h"
#include "UI/Elements/GamepadIcons.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr UiTextId kPageLabels[] = {UiTextId::PauseCamera, UiTextId::PauseAudio, UiTextId::PauseDisplay};
    static_assert(std::size(kPageLabels) == static_cast<std::size_t>(PreferencePage::Count));
    constexpr UiTextId kToggleLabels[] = {UiTextId::PauseOff, UiTextId::PauseOn};
}

struct PauseMenuView::DrawContext
{
    Renderer& Target;
    TextRenderer& TextTarget;
    const PauseMenuDefinition& Definition;
    const PauseMenuStyle& Style;
    const PauseMenuViewState& State;
    const PlayerPreferencesData& Preferences;
    const UiTextData& Texts;
    float Width;
    float Height;
};

bool PauseMenuView::Initialize(std::string& error)
{
    return m_Quads.Initialize(error);
}

// 斜めの帯(平行四辺形)を 1 枚積む。選択枠・タブ・スライダー・選択肢の色塊はすべてこれで作る。
// 左右の斜め幅は BandSlope で決まり、ここではまだ画面へ描かない。
void PauseMenuView::Band(const DrawContext& c, float left, float top, float width, float height, const Color& color)
{
    const float offset = std::min(height * c.Style.BandSlope, width * 0.5f);
    m_Quads.AddQuad({left, top}, {left + width - offset, top}, {left + width, top + height}, {left + offset, top + height}, color);
}

void PauseMenuView::Text(const DrawContext& c, const wchar_t* label, float left, float top, float width, float height,
    const Color& color, bool isCentered)
{
    TextStyle style;
    style.Font = FontName::NotoSansJP;
    style.Size = c.Style.FontSize * (c.Height / c.Style.ReferenceHeight);
    style.Weight = DWRITE_FONT_WEIGHT_BOLD;
    style.Color = D2D1::ColorF(color.x, color.y, color.z, color.w);
    style.Alignment = isCentered ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING;
    if (SUCCEEDED(c.TextTarget.SetFont(style)))
    {
        c.TextTarget.DrawStringInBox(label, {left, top}, {width, height});
    }
}

void PauseMenuView::Draw(Renderer& renderer, const PauseMenuDefinition& definition, const PauseMenuViewState& state,
    const PlayerPreferencesData& preferences, const UiTextData& texts, GamepadIcons& icons)
{
    TextRenderer* text = renderer.GetTextRenderer();
    if (state.Screen == PauseMenuScreen::Closed || !text) return;

    const bool isPhoto = state.Screen == PauseMenuScreen::PhotoMode;
    if (isPhoto && !state.IsHudVisible) return;

    const PauseMenuStyle& s = definition.Style;
    const float w = static_cast<float>(renderer.GetWidth());
    const float h = static_cast<float>(renderer.GetHeight());
    const DrawContext c{renderer, *text, definition, s, state, preferences, texts, w, h};
    // 以降の AddRect / AddQuad / Band は、この 1 フレーム分の頂点バッファへ追加される。
    m_Quads.Begin();
    if (isPhoto)
    {
        m_Quads.AddRect(0, h * s.FooterTop, w, h * (1.0f - s.FooterTop), s.Bars);
        Text(c, texts.GetText(UiTextId::PausePhoto).c_str(), w * s.PhotoTitleLeft, h * s.PhotoTitleTop, w * s.PhotoTitleWidth, h * s.TitleHeight, s.Text);
    }
    else
    {
        m_Quads.AddRect(0, 0, w, h, s.Overlay);
        m_Quads.AddRect(0, 0, w, h * s.HeaderBottom, s.Bars);
        m_Quads.AddRect(0, h * s.FooterTop, w, h * (1.0f - s.FooterTop), s.Bars);
        m_Quads.AddQuad({w * s.RibbonTopLeftX, h * s.RibbonTopLeftY}, {w * s.RibbonTopRightX, h * s.RibbonTopRightY},
            {w * s.RibbonBottomRightX, h * s.RibbonBottomRightY}, {w * s.RibbonBottomLeftX, h * s.RibbonBottomLeftY}, s.Ribbon);
        Text(c, texts.GetText(UiTextId::PauseOptions).c_str(), w * s.TitleLeft, h * s.TitleTop, w * s.TitleWidth, h * s.TitleHeight, s.Text);
        if (state.Screen == PauseMenuScreen::MainMenu)
        {
            DrawMain(c);
        }
        else if (state.Screen == PauseMenuScreen::Options)
        {
            DrawOptions(c);
        }
        else
        {
            DrawConfirmation(c);
        }
        if (!state.Message.empty())
        {
            TextStyle style;
            style.Size = s.FontSize * (h / s.ReferenceHeight);
            style.Color = D2D1::ColorF(s.Text.x, s.Text.y, s.Text.z, s.Text.w);
            if (SUCCEEDED(text->SetFont(style)))
            {
                text->DrawStringUtf8(state.Message, {w * s.TitleLeft, h * s.MessageTop});
            }
        }
    }
    // 色塊の上にアイコンを描き、文字は Game::Draw の DrawText が最後に重ねる。
    m_Quads.Draw(renderer);
    DrawPrompts(c, icons);
}

void PauseMenuView::DrawPrompts(const DrawContext& c, GamepadIcons& icons)
{
    const PauseMenuStyle& s = c.Style;
    TextStyle style;
    style.Size = s.FontSize * (c.Height / s.ReferenceHeight);
    style.Weight = DWRITE_FONT_WEIGHT_BOLD;
    style.Color = D2D1::ColorF(s.Text.x, s.Text.y, s.Text.z, s.Text.w);
    const Vector2 position{0.0f, c.Height * s.FooterTextTop};
    const Vector2 size{c.Width, c.Height * s.FooterTextHeight};
    const UiTextData& texts = c.Texts;
    using Control = GamepadControl;

    if (c.State.Screen == PauseMenuScreen::PhotoMode)
    {
        const GamepadPrompt prompts[] =
        {
            {texts.GetText(UiTextId::PromptMove), Control::LeftStick},
            {texts.GetText(UiTextId::PromptHeight), Control::ZL, Control::ZR},
            {texts.GetText(UiTextId::PromptLook), Control::RightStick},
            {texts.GetText(UiTextId::PromptToggleHud), Control::FaceUp},
            {texts.GetText(UiTextId::PromptBack), Control::FaceRight, Control::Plus},
        };
        icons.DrawPrompts(c.TextTarget, style, prompts, position, size);
        return;
    }
    if (c.State.Screen == PauseMenuScreen::Options)
    {
        const GamepadPrompt prompts[] =
        {
            {texts.GetText(UiTextId::PromptSelect), Control::DpadVertical},
            {texts.GetText(UiTextId::PromptAdjust), Control::DpadHorizontal},
            {texts.GetText(UiTextId::PromptChangeTab), Control::L, Control::R},
            {texts.GetText(UiTextId::PromptResetItem), Control::FaceUp},
            {texts.GetText(UiTextId::PromptResetTab), Control::FaceLeft},
            {texts.GetText(UiTextId::PromptBack), Control::FaceRight},
        };
        icons.DrawPrompts(c.TextTarget, style, prompts, position, size);
        return;
    }
    const bool isMainMenu = c.State.Screen == PauseMenuScreen::MainMenu;
    const Control select = isMainMenu ? Control::DpadVertical : Control::DpadAllDirections;
    std::optional<Control> secondBack;
    if (isMainMenu)
    {
        secondBack = Control::Plus;
    }
    const GamepadPrompt prompts[] =
    {
        {texts.GetText(UiTextId::PromptSelect), select},
        {texts.GetText(UiTextId::PromptConfirm), Control::FaceDown},
        {texts.GetText(UiTextId::PromptBack), Control::FaceRight, secondBack},
    };
    icons.DrawPrompts(c.TextTarget, style, prompts, position, size);
}

void PauseMenuView::DrawMain(const DrawContext& c)
{
    const PauseMenuStyle& s = c.Style;
    const float w = c.Width, h = c.Height;
    for (int index = 0; index < static_cast<int>(std::size(kPauseMenuMainItems)); ++index)
    {
        const bool isSelected = index == c.State.SelectedMain;
        const float top = h * (s.MainTop + s.MainPitch * static_cast<float>(index));
        const float left = w * (s.MainLeft + s.MainDiagonal * static_cast<float>(index));
        if (isSelected)
        {
            Band(c, left - w * (s.MainInset + s.MainFocusLeftExtra), top - h * s.FocusTopInset,
            w * (s.MainWidth + s.MainFocusWidthExtra), h * (s.MainHeight + s.FocusHeightExtra), s.Focus);
        }
        Band(c, left - w * s.MainInset, top, w * s.MainWidth, h * s.MainHeight, isSelected ? s.Selected : s.Unselected);
        Text(c, c.Texts.GetText(kPauseMenuMainItems[index].LabelId).c_str(), left, top + h * s.TextTopInset, w * s.MainWidth,
            h * (s.MainHeight - s.TextTopInset), isSelected ? s.SelectedText : s.Text);
    }
}

// ラベルの文字数に応じて幅を配分し、長いラベルが枠で切れないようにする。
void PauseMenuView::DrawChoiceRow(const DrawContext& c, const PreferenceBinding& binding, float controlLeft,
    float controlTop, float controlWidth, float controlHeight, float value)
{
    const PauseMenuStyle& s = c.Style;
    const int count = binding.Toggle ? static_cast<int>(std::size(kToggleLabels)) : static_cast<int>(binding.Choices.size());
    if (count <= 0) return;

    const auto label = [&c, &binding](int choice) -> const std::wstring&
    {
        if (binding.Toggle)
        {
            return c.Texts.GetText(kToggleLabels[choice]);
        }
        return c.Texts.GetText(binding.Choices[static_cast<std::size_t>(choice)]);
    };
    float totalWeight = 0.0f;
    for (int choice = 0; choice < count; ++choice)
    {
        totalWeight += static_cast<float>(label(choice).size()) + s.ChoiceTextPadding;
    }
    const float choiceGap = s.ChoiceGap * (c.Height / s.ReferenceHeight);
    const float usableWidth = c.Width * controlWidth - choiceGap * static_cast<float>(count - 1);
    float x = controlLeft;
    for (int choice = 0; choice < count; ++choice)
    {
        const bool isSelected = static_cast<int>(value) == choice;
        const float weight = static_cast<float>(label(choice).size()) + s.ChoiceTextPadding;
        const float width = usableWidth * weight / totalWeight;
        Band(c, x, controlTop, width, controlHeight, isSelected ? s.Selected : s.Unselected);
        const bool isDisabled = binding.Choice == &PlayerPreferencesData::Resolution && choice > c.State.MaxResolution;
        Color textColor = isSelected ? s.SelectedText : s.Text;
        if (isDisabled)
        {
            textColor = Color(0.45f, 0.45f, 0.45f, 1.0f);
        }
        Text(c, label(choice).c_str(), x, controlTop, width, controlHeight, textColor, true);
        x += width + choiceGap;
    }
}

void PauseMenuView::DrawOptions(const DrawContext& c)
{
    const PauseMenuStyle& s = c.Style;
    const float w = c.Width, h = c.Height;
    for (int page = 0; page < static_cast<int>(PreferencePage::Count); ++page)
    {
        const bool isSelected = page == static_cast<int>(c.State.Page);
        const float left = w * (s.TabLeft + s.TabPitch * static_cast<float>(page));
        if (isSelected)
        {
            Band(c, left, h * s.TabTop, w * s.TabWidth, h * s.TabHeight, s.Selected);
        }
        Text(c, c.Texts.GetText(kPageLabels[page]).c_str(), left, h * s.TabTop, w * s.TabWidth, h * s.TabHeight, isSelected ? s.SelectedText : s.Text, true);
    }
    const std::vector<const PreferenceOption*>& options = c.State.PageOptions;
    const int scroll = std::max(0, c.State.SelectedOption - c.Definition.FocusRow);
    for (std::size_t index = 0; index < options.size(); ++index)
    {
        const PreferenceOption* optionPointer = options[index];
        if (!optionPointer || !optionPointer->Binding)
        {
            continue;
        }
        const int row = static_cast<int>(index) - scroll;
        const float top = h * (s.OptionTop + s.OptionPitch * static_cast<float>(row));
        const float left = w * (s.OptionLeft + s.OptionDiagonal * static_cast<float>(row));
        // 幾何と文字を同じ条件で切り、ヘッダーの上に行を描かない。
        if (row < 0 || top + h * s.OptionHeight > h * s.FooterTop || left >= w)
        {
            continue;
        }
        const PreferenceOption& option = *optionPointer;
        const PreferenceBinding& binding = *option.Binding;
        float controlWidth = s.SliderWidth + s.SliderValueGap + s.SliderValueWidth;
        if (binding.Toggle)
        {
            controlWidth = s.ToggleWidth;
        }
        else if (binding.Choice)
        {
            controlWidth = s.ChoiceWidth;
        }
        if (static_cast<int>(index) == c.State.SelectedOption)
        {
            Band(c, left - w * s.OptionInset, top - h * s.FocusTopInset,
                w * (s.ControlOffset + controlWidth + s.RowPadding + s.OptionInset),
                h * (s.OptionHeight + s.FocusHeightExtra), s.Focus);
        }
        Text(c, c.Texts.GetText(binding.LabelId).c_str(), left + w * s.LabelInset, top + h * s.TextTopInset,
            w * (s.ControlOffset - s.LabelInset), h * (s.OptionHeight - s.TextTopInset), s.Text);
        const float controlLeft = left + w * s.ControlOffset;
        const float controlTop = top + h * s.ControlTopInset;
        const float controlHeight = h * s.ControlHeight;
        const float value = PlayerPreferences::GetDisplayValue(c.Preferences, binding, c.State.AuthoredShadowQuality);
        if (binding.Toggle || binding.Choice)
        {
            DrawChoiceRow(c, binding, controlLeft, controlTop, controlWidth, controlHeight, value);
        }
        else
        {
            const float range = option.Maximum - option.Minimum;
            const float normalized = (range > 0.0f) ? std::clamp((value - option.Minimum) / range, 0.0f, 1.0f) : 0.0f;
            const float width = w * s.SliderWidth, trackHeight = controlHeight * s.SliderTrackHeight;
            const float trackTop = controlTop + (controlHeight - trackHeight) * 0.5f;
            const float handleWidth = trackHeight * s.SliderHandleWidth;
            Band(c, controlLeft, trackTop, width, trackHeight, s.Unselected);
            Band(c, controlLeft, trackTop, std::max(handleWidth, width * normalized), trackHeight, s.Selected);
            Band(c, controlLeft + (width - handleWidth) * normalized, controlTop, handleWidth, controlHeight, s.Selected);
            const std::wstring percent = std::to_wstring(static_cast<int>(std::lround(value * 100.0f))) + L"%";
            Text(c, percent.c_str(), controlLeft + width + w * s.SliderValueGap, controlTop, w * s.SliderValueWidth,
                controlHeight, s.Text, true);
        }
    }
}

void PauseMenuView::DrawConfirmation(const DrawContext& c)
{
    const PauseMenuStyle& s = c.Style;
    const float w = c.Width, h = c.Height;
    m_Quads.AddRect(w * s.ConfirmLeft, h * s.ConfirmTop, w * s.ConfirmWidth, h * s.ConfirmHeight, s.Confirmation);
    UiTextId question = UiTextId::PauseResetPage;
    if (c.State.Screen == PauseMenuScreen::ConfirmTitle)
    {
        question = UiTextId::PauseConfirmTitle;
    }
    else if (c.State.Screen == PauseMenuScreen::ConfirmResetItem)
    {
        question = UiTextId::PauseResetItem;
    }
    Text(c, c.Texts.GetText(question).c_str(), w * s.ConfirmLeft, h * s.ConfirmTextTop, w * s.ConfirmWidth, h * s.ConfirmTextHeight, s.Text, true);
    for (int choice = 0; choice < 2; ++choice)
    {
        const bool isSelected = c.State.IsConfirmYes == (choice == 0);
        const float left = w * (s.ConfirmButtonLeft + static_cast<float>(choice) * s.ConfirmButtonPitch);
        if (isSelected)
        {
            Band(c, left - w * s.ConfirmFocusLeftExtra, h * (s.ConfirmButtonTop - s.FocusTopInset),
            w * (s.ConfirmButtonWidth + s.ConfirmFocusWidthExtra), h * (s.ConfirmButtonHeight + s.FocusHeightExtra), s.Focus);
        }
        Band(c, left, h * s.ConfirmButtonTop, w * s.ConfirmButtonWidth, h * s.ConfirmButtonHeight, isSelected ? s.Selected : s.Unselected);
        const UiTextId answer = (choice == 0) ? UiTextId::PauseYes : UiTextId::PauseNo;
        Text(c, c.Texts.GetText(answer).c_str(), left, h * s.ConfirmButtonTop, w * s.ConfirmButtonWidth,
            h * s.ConfirmButtonHeight, isSelected ? s.SelectedText : s.Text, true);
    }
}
