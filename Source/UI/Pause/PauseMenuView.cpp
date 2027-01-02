#include "UI/Pause/PauseMenuView.h"

#include <algorithm>
#include <cmath>

#include "Core/EnumTable.h"
#include "Core/Preferences/PlayerPreferences.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Text/TextRenderer.h"
#include "UI/Elements/GamepadIcons.h"

using namespace DirectX::SimpleMath;

namespace
{
    struct PageLabel
    {
        PreferencePage Page;
        UiTextId Text;
    };
    constexpr PageLabel kPageLabels[] =
    {
        {PreferencePage::Camera, UiTextId::PauseCamera},
        {PreferencePage::Audio, UiTextId::PauseAudio},
        {PreferencePage::Display, UiTextId::PauseDisplay},
        {PreferencePage::Controls, UiTextId::PauseControls},
    };
    static_assert(std::size(kPageLabels) == static_cast<std::size_t>(PreferencePage::Count), "kPageLabels must list every PreferencePage.");
    static_assert(EnumTable::HasUniqueValues(kPageLabels, &PageLabel::Page), "kPageLabels must not repeat a PreferencePage.");
    constexpr UiTextId kToggleLabels[] = {UiTextId::PauseOff, UiTextId::PauseOn};

    struct ColumnLabel
    {
        BindingDevice Device;
        UiTextId Text;
    };
    constexpr ColumnLabel kColumnLabels[] =
    {
        {BindingDevice::Keyboard, UiTextId::PauseControlsKeyboard},
        {BindingDevice::Mouse, UiTextId::PauseControlsMouse},
        {BindingDevice::Gamepad, UiTextId::PauseControlsGamepad},
    };
    static_assert(std::size(kColumnLabels) == static_cast<std::size_t>(BindingDevice::Count), "kColumnLabels must list every BindingDevice.");
    static_assert(EnumTable::HasUniqueValues(kColumnLabels, &ColumnLabel::Device), "kColumnLabels must not repeat a BindingDevice.");

    // 操作ページの行。上から順に表示し、見出しの行と固定操作の行を挟む。
    enum class ControlsLineKind { Group, Action, Move, Look };
    struct ControlsLine
    {
        ControlsLineKind Kind;
        UiTextId Label;
        RebindableAction Action = RebindableAction::LightAttack;
    };
    constexpr ControlsLine kControlsLines[] =
    {
        {ControlsLineKind::Group, UiTextId::PauseControlsGroupCombat},
        {ControlsLineKind::Action, UiTextId::PauseControlsLightAttack, RebindableAction::LightAttack},
        {ControlsLineKind::Action, UiTextId::PauseControlsHeavyAttack, RebindableAction::HeavyAttack},
        {ControlsLineKind::Action, UiTextId::PauseControlsDash, RebindableAction::Dash},
        {ControlsLineKind::Action, UiTextId::PauseControlsJump, RebindableAction::Jump},
        {ControlsLineKind::Action, UiTextId::PauseControlsLockOn, RebindableAction::LockOn},
        {ControlsLineKind::Action, UiTextId::PauseControlsGuard, RebindableAction::Guard},
        {ControlsLineKind::Group, UiTextId::PauseControlsGroupGeneral},
        {ControlsLineKind::Action, UiTextId::PauseControlsInteract, RebindableAction::Interact},
        {ControlsLineKind::Action, UiTextId::PauseControlsCameraReset, RebindableAction::CameraReset},
        {ControlsLineKind::Action, UiTextId::PauseControlsWalk, RebindableAction::Walk},
        {ControlsLineKind::Group, UiTextId::PauseControlsGroupDrone},
        {ControlsLineKind::Action, UiTextId::PauseControlsDroneFire, RebindableAction::DroneFire},
        {ControlsLineKind::Group, UiTextId::PauseControlsGroupCombo},
        {ControlsLineKind::Action, UiTextId::PauseControlsComboModifier, RebindableAction::ComboModifier},
        {ControlsLineKind::Action, UiTextId::PauseControlsSelfDestruct, RebindableAction::SelfDestruct},
        {ControlsLineKind::Action, UiTextId::PauseControlsDroneProgram, RebindableAction::DroneProgram},
        {ControlsLineKind::Group, UiTextId::PauseControlsGroupFixed},
        {ControlsLineKind::Move, UiTextId::PauseControlsMove},
        {ControlsLineKind::Look, UiTextId::PauseControlsLook},
    };
    // 選択の番号。見出しは選べないので -1。
    constexpr int GetControlsRow(const ControlsLine& line)
    {
        switch (line.Kind)
        {
        case ControlsLineKind::Action: return static_cast<int>(line.Action);
        case ControlsLineKind::Move: return kControlsMoveRow;
        case ControlsLineKind::Look: return kControlsLookRow;
        default: return -1;
        }
    }
    // 操作の行を探す。見出しと固定操作の行は Action を使わないので除く。
    constexpr const ControlsLine* FindActionLine(RebindableAction action)
    {
        for (const ControlsLine& line : kControlsLines)
        {
            if (line.Kind == ControlsLineKind::Action && line.Action == action) return &line;
        }
        return nullptr;
    }
    consteval bool HasEveryActionLine()
    {
        for (int action = 0; action < static_cast<int>(RebindableAction::Count); ++action)
        {
            if (!FindActionLine(static_cast<RebindableAction>(action))) return false;
        }
        return true;
    }
    static_assert(HasEveryActionLine(), "kControlsLines must list every RebindableAction.");
    // 選択中の行の下に、いつも見せておく行数。端に着く前に送り始める。
    constexpr int kControlsScrollLead = 3;
    const Color kLockedText(0.45f, 0.45f, 0.45f, 1.0f);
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

// ===== 準備 =====

bool PauseMenuView::Initialize(std::string& error)
{
    return m_Quads.Initialize(error);
}

// ===== 毎フレーム =====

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
        // 上下の端は画面の外にあるので、横の位置だけを動かして斜めから縦へ直す。
        const float progress = state.ControlsRibbonProgress;
        const float upright = progress * progress * (3.0f - 2.0f * progress);
        const float uprightLeft = s.ControlsRibbonLeft;
        const float uprightRight = s.ControlsRibbonLeft + s.ControlsRibbonWidth;
        m_Quads.AddQuad({w * std::lerp(s.RibbonTopLeftX, uprightLeft, upright), h * s.RibbonTopLeftY},
            {w * std::lerp(s.RibbonTopRightX, uprightRight, upright), h * s.RibbonTopRightY},
            {w * std::lerp(s.RibbonBottomRightX, uprightRight, upright), h * s.RibbonBottomRightY},
            {w * std::lerp(s.RibbonBottomLeftX, uprightLeft, upright), h * s.RibbonBottomLeftY}, s.Ribbon);
        Text(c, texts.GetText(UiTextId::PauseOptions).c_str(), w * s.TitleLeft, h * s.TitleTop, w * s.TitleWidth, h * s.TitleHeight, s.Text);
        if (state.Screen == PauseMenuScreen::MainMenu)
        {
            DrawMain(c);
        }
        else if (state.Screen == PauseMenuScreen::Options)
        {
            DrawOptions(c);
            if (state.Page == PreferencePage::Controls)
            {
                DrawControls(c, icons, false);
            }
        }
        else
        {
            DrawConfirmation(c);
        }
        if (state.Message)
        {
            TextStyle style;
            style.Size = s.FontSize * (h / s.ReferenceHeight);
            style.Color = D2D1::ColorF(s.Text.x, s.Text.y, s.Text.z, s.Text.w);
            if (SUCCEEDED(text->SetFont(style)))
            {
                text->DrawString(texts.GetText(*state.Message), {w * s.TitleLeft, h * s.MessageTop});
            }
        }
    }
    // 色塊の上にアイコンを描き、文字は Game::Draw の DrawText が最後に重ねる。
    m_Quads.Draw(renderer);
    if (state.Screen == PauseMenuScreen::Options && state.Page == PreferencePage::Controls)
    {
        DrawControls(c, icons, true);
    }
    DrawPrompts(c, icons);
}

// ===== 細部 =====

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

void PauseMenuView::DrawPrompts(const DrawContext& c, GamepadIcons& icons)
{
    const PauseMenuStyle& s = c.Style;
    TextStyle style;
    style.Size = s.FontSize * (c.Height / s.ReferenceHeight);
    style.Weight = DWRITE_FONT_WEIGHT_BOLD;
    style.Color = D2D1::ColorF(s.Text.x, s.Text.y, s.Text.z, s.Text.w);
    const Vector2 position{0.0f, c.Height * s.FooterTextTop};
    const Vector2 size{c.Width, c.Height * s.FooterTextHeight};
    // 画像は各文の !input(名前) で決まる。
    if (c.State.Screen == PauseMenuScreen::PhotoMode)
    {
        constexpr UiTextId kPrompts[] = {UiTextId::PromptMove, UiTextId::PromptHeight, UiTextId::PromptLook,
            UiTextId::PromptToggleHud, UiTextId::PromptBackOrPause};
        icons.DrawInputPrompts(c.TextTarget, style, c.Texts, kPrompts, position, size);
        return;
    }
    if (c.State.Screen == PauseMenuScreen::Options && c.State.Page == PreferencePage::Controls)
    {
        if (c.State.IsCapturing)
        {
            constexpr UiTextId kPrompts[] = {UiTextId::PromptCancel};
            icons.DrawInputPrompts(c.TextTarget, style, c.Texts, kPrompts, position, size);
            return;
        }
        constexpr UiTextId kPrompts[] = {UiTextId::PromptSelectDirections, UiTextId::PromptChangeBinding, UiTextId::PromptChangeTab,
            UiTextId::PromptResetItem, UiTextId::PromptResetTab, UiTextId::PromptBack};
        icons.DrawInputPrompts(c.TextTarget, style, c.Texts, kPrompts, position, size);
        return;
    }
    if (c.State.Screen == PauseMenuScreen::Options)
    {
        constexpr UiTextId kPrompts[] = {UiTextId::PromptSelect, UiTextId::PromptAdjust, UiTextId::PromptChangeTab,
            UiTextId::PromptResetItem, UiTextId::PromptResetTab, UiTextId::PromptBack};
        icons.DrawInputPrompts(c.TextTarget, style, c.Texts, kPrompts, position, size);
        return;
    }
    if (c.State.Screen == PauseMenuScreen::MainMenu)
    {
        constexpr UiTextId kPrompts[] = {UiTextId::PromptSelect, UiTextId::PromptConfirm, UiTextId::PromptBackOrPause};
        icons.DrawInputPrompts(c.TextTarget, style, c.Texts, kPrompts, position, size);
        return;
    }
    constexpr UiTextId kPrompts[] = {UiTextId::PromptSelectDirections, UiTextId::PromptConfirm, UiTextId::PromptBack};
    icons.DrawInputPrompts(c.TextTarget, style, c.Texts, kPrompts, position, size);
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
        Text(c, c.Texts.GetText(EnumTable::Find(kPageLabels, &PageLabel::Page, static_cast<PreferencePage>(page)).Text).c_str(), left, h * s.TabTop, w * s.TabWidth, h * s.TabHeight, isSelected ? s.SelectedText : s.Text, true);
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

// 色塊と文字の段と、その上に重ねる画像の段で同じ配置を使う。
void PauseMenuView::DrawControls(const DrawContext& c, GamepadIcons& icons, bool isIconPass)
{
    const PauseMenuStyle& s = c.Style;
    const float w = c.Width, h = c.Height;
    const float left = w * s.ControlsLeft;
    const float labelLeft = left + w * s.LabelInset;
    const float labelWidth = w * (s.ControlsCellOffset - s.LabelInset);
    const float controlLeft = left + w * s.ControlsCellOffset;
    const float cellGap = s.ChoiceGap * (h / s.ReferenceHeight);
    const int columnCount = static_cast<int>(BindingDevice::Count);
    const float cellWidth = (w * s.ChoiceWidth - cellGap * static_cast<float>(columnCount - 1)) / static_cast<float>(columnCount);
    const float cellHeight = h * s.ControlHeight;
    const float iconSize = cellHeight * 0.9f;
    const float pitch = h * s.ControlsPitch;
    const auto cellLeft = [&](int column) { return controlLeft + static_cast<float>(column) * (cellWidth + cellGap); };

    // 見出しの行。直前の変更の結果は名前の列に収まらないので、タブの上に出す。
    const float headerTop = h * s.OptionTop;
    if (!isIconPass)
    {
        for (int column = 0; column < columnCount; ++column)
        {
            Text(c, c.Texts.GetText(EnumTable::Find(kColumnLabels, &ColumnLabel::Device, static_cast<BindingDevice>(column)).Text).c_str(), cellLeft(column), headerTop, cellWidth, cellHeight, s.Text, true);
        }
        const PauseControlsNotice& notice = c.State.ControlsNotice;
        const float noticeTop = h * s.TitleTop;
        const float noticeWidth = w * (s.ControlsCellOffset + s.ChoiceWidth);
        const float noticeHeight = h * s.TitleHeight;
        if (notice.Type == PauseControlsNotice::Kind::Reserved)
        {
            Text(c, c.Texts.GetText(UiTextId::PauseControlsReserved).c_str(), left, noticeTop, noticeWidth, noticeHeight, s.Text);
        }
        else if (notice.Type == PauseControlsNotice::Kind::Swapped)
        {
            std::wstring message = c.Texts.GetText(UiTextId::PauseControlsSwapped);
            const std::wstring& swapped = c.Texts.GetText(FindActionLine(notice.SwappedAction)->Label);
            if (const std::size_t at = message.find(L"{0}"); at != std::wstring::npos) message.replace(at, 3, swapped);
            Text(c, message.c_str(), left, noticeTop, noticeWidth, noticeHeight, s.Text);
        }
    }

    // 選択中の行が見える範囲に入るよう送る。
    const int lineCount = static_cast<int>(std::size(kControlsLines));
    const float listTop = headerTop + pitch;
    const int visibleCount = std::max(1, static_cast<int>((h * s.FooterTop - listTop - cellHeight) / pitch) + 1);
    int selectedLine = 0;
    for (int line = 0; line < lineCount; ++line)
    {
        if (GetControlsRow(kControlsLines[line]) == c.State.SelectedOption)
        {
            selectedLine = line;
        }
    }
    const int maxScroll = std::max(0, lineCount - visibleCount);
    const int lastUnscrolledLine = std::max(0, visibleCount - 1 - kControlsScrollLead);
    const int scroll = std::clamp(selectedLine - lastUnscrolledLine, 0, maxScroll);
    for (int line = scroll; line < std::min(lineCount, scroll + visibleCount); ++line)
    {
        const ControlsLine& entry = kControlsLines[line];
        const float top = listTop + pitch * static_cast<float>(line - scroll);
        const std::wstring& label = c.Texts.GetText(entry.Label);
        if (entry.Kind == ControlsLineKind::Group)
        {
            if (!isIconPass) Text(c, label.c_str(), left, top, w * s.ControlsCellOffset, cellHeight, s.Selected);
            continue;
        }
        const bool isSelectedRow = line == selectedLine;
        // 未実装の操作は割り当てを見せるだけで、固定の行と同じく灰色にする。
        const bool isUnimplemented = entry.Kind == ControlsLineKind::Action && ControlBindings::GetAction(entry.Action).IsUnimplemented;
        if (!isIconPass)
        {
            if (isSelectedRow)
            {
                Band(c, left - w * s.OptionInset, top - h * s.FocusTopInset,
                    w * (s.ControlsCellOffset + s.ChoiceWidth + s.RowPadding + s.OptionInset), cellHeight + h * s.FocusHeightExtra, s.Focus);
            }
            const bool isActive = entry.Kind == ControlsLineKind::Action && !isUnimplemented;
            Text(c, label.c_str(), labelLeft, top, labelWidth, cellHeight, isActive ? s.Text : kLockedText);
        }
        const auto drawCell = [&](int column, bool isSelected, bool isEditable, bool isWaiting)
        {
            Band(c, cellLeft(column), top, cellWidth, cellHeight,
                isSelected ? s.Selected : (isEditable ? s.Unselected : s.Unselected * Color(1.0f, 1.0f, 1.0f, 0.5f)));
            if (!isSelected || isWaiting) return;

            // アイコンは白いので、選択中は白い縁だけを残して内側を暗くする。
            const float border = h * s.FocusTopInset * 0.5f;
            const float inset = border * (1.0f + s.BandSlope);
            Band(c, cellLeft(column) + inset, top + border, cellWidth - inset * 2.0f, cellHeight - border * 2.0f, s.Unselected);
        };
        for (int column = 0; column < columnCount; ++column)
        {
            const BindingDevice device = static_cast<BindingDevice>(column);
            const bool isSelectedCell = isSelectedRow && column == c.State.SelectedColumn;
            const Vector2 center{cellLeft(column) + cellWidth * 0.5f, top + cellHeight * 0.5f};
            if (entry.Kind != ControlsLineKind::Action)
            {
                // 固定の操作は表示だけ。視点のキーは一枚の画像がないので文字で出す。
                if (!isIconPass)
                {
                    drawCell(column, isSelectedCell, false, false);
                    const bool isLookKeys = entry.Kind == ControlsLineKind::Look && device == BindingDevice::Keyboard;
                    const bool isEmpty = entry.Kind == ControlsLineKind::Move && device == BindingDevice::Mouse;
                    if (isLookKeys || isEmpty)
                    {
                        Text(c, isLookKeys ? L"I J K L" : L"—", cellLeft(column), top, cellWidth, cellHeight, kLockedText, true);
                    }
                    continue;
                }
                const float opacity = 0.6f;
                if (entry.Kind == ControlsLineKind::Move)
                {
                    if (device == BindingDevice::Keyboard) icons.Draw(KeyboardMouseControl::Wasd, center, iconSize, opacity);
                    if (device == BindingDevice::Gamepad) icons.Draw(GamepadControl::LeftStick, center, iconSize, opacity);
                }
                else
                {
                    if (device == BindingDevice::Mouse) icons.Draw(KeyboardMouseControl::MouseMove, center, iconSize, opacity);
                    if (device == BindingDevice::Gamepad) icons.Draw(GamepadControl::RightStick, center, iconSize, opacity);
                }
                continue;
            }

            const bool isEditable = !isUnimplemented && ControlBindings::IsEditable(entry.Action, device);
            const bool isWaiting = isSelectedCell && c.State.IsCapturing;
            const ControlBindings::ActionInfo& info = ControlBindings::GetAction(entry.Action);
            const bool isFixedChord = device == BindingDevice::Gamepad && info.FixedGamepadChord[0] != 0;
            const std::uint32_t value = isFixedChord ? info.FixedGamepadChord[1] : c.Preferences.Controls.Get(entry.Action, device);
            // 組み合わせは「組み合わせボタン + 後のボタン」を並べる。変えるのは後のボタンだけ。
            const bool isCombo = isFixedChord || (device == BindingDevice::Gamepad && value != 0 && info.IsGamepadCombo);
            if (isIconPass)
            {
                if (isWaiting) continue;
                const float opacity = isUnimplemented ? 0.6f : 1.0f;
                const Vector2 offset{isCombo ? iconSize : 0.0f, 0.0f};
                if (isCombo)
                {
                    const std::uint32_t modifier = isFixedChord ? info.FixedGamepadChord[0]
                        : c.Preferences.Controls.Get(RebindableAction::ComboModifier, device);
                    icons.DrawBinding(device, modifier, center - offset, iconSize, opacity);
                }
                icons.DrawBinding(device, value, center + offset, iconSize, opacity);
                continue;
            }
            drawCell(column, isSelectedCell, isEditable, isWaiting);
            if (isWaiting)
            {
                Text(c, c.Texts.GetText(UiTextId::PauseControlsWaiting).c_str(), cellLeft(column), top, cellWidth, cellHeight, s.SelectedText, true);
            }
            else if (value == 0 || !ControlBindings::FindName(device, value))
            {
                Text(c, L"—", cellLeft(column), top, cellWidth, cellHeight, kLockedText, true);
            }
            else if (isCombo)
            {
                Text(c, L"+", cellLeft(column), top, cellWidth, cellHeight, isUnimplemented ? kLockedText : s.Text, true);
            }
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
