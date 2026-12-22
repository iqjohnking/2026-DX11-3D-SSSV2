#include "UI/HUD/ActionHintsUI.h"

#include <algorithm>
#include <iterator>
#include <memory>

#include "Core/EnumTable.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Text/TextRenderer.h"

#include "UI/Elements/GamepadIcons.h"
#include "UI/HUD/ActionHintsDataLoader.h"
#include "UI/UiTextData.h"

using namespace DirectX::SimpleMath;

namespace
{
    struct HintLabel
    {
        ActionHintId Hint;
        UiTextId Text;
    };

    // 並び順に意味はない。操作と表示文を一行ずつ結び付ける。
    constexpr HintLabel kLabels[] =
    {
        {ActionHintId::AttackA, UiTextId::HudHintAttackA},
        {ActionHintId::AttackB, UiTextId::HudHintAttackB},
        {ActionHintId::AttackC, UiTextId::HudHintAttackC},
        {ActionHintId::HeavyAttack, UiTextId::HudHintHeavyAttack},
        {ActionHintId::AirHeavyAttack, UiTextId::HudHintAirHeavyAttack},
        {ActionHintId::AirAttack, UiTextId::HudHintAirAttack},
        {ActionHintId::Jump, UiTextId::HudHintJump},
        {ActionHintId::DoubleJump, UiTextId::HudHintDoubleJump},
        {ActionHintId::Dodge, UiTextId::HudHintDodge},
        {ActionHintId::ContinueRun, UiTextId::HudHintContinueRun},
        {ActionHintId::JustEvadeCounter, UiTextId::HudHintJustEvadeCounter},
        {ActionHintId::JustEvadeWarp, UiTextId::HudHintJustEvadeWarp},
    };

    static_assert(std::size(kLabels) == static_cast<std::size_t>(ActionHintId::Count), "kLabels must list every ActionHintId.");
    static_assert(EnumTable::HasUniqueValues(kLabels, &HintLabel::Hint), "kLabels must not repeat an ActionHintId.");
}

bool ActionHintsUI::Initialize(std::string& error)
{
    m_IsInitialized = ActionHintsDataLoader::Load(m_Definition, error);
    return m_IsInitialized;
}

bool ActionHintsUI::Draw(Renderer& renderer, GamepadIcons& icons, const UiTextData& texts, std::span<const ActionHint> hints)
{
    if (!m_IsInitialized) return false;

    if (hints.empty()) return true;

    TextRenderer* text = renderer.GetTextRenderer();
    if (!text) return false;

    const float width = static_cast<float>(renderer.GetWidth());
    const float height = static_cast<float>(renderer.GetHeight());
    if (width <= 0.0f || height <= 0.0f) return true;

    const ActionHintsDefinition& definition = m_Definition;
    const float scale = std::min(width / definition.ReferenceWidth, height / definition.ReferenceHeight);
    TextStyle style;
    style.Size = definition.FontSize * scale;
    style.Alignment = DWRITE_TEXT_ALIGNMENT_TRAILING;
    style.Color = {definition.Color[0], definition.Color[1], definition.Color[2], definition.Color[3]};
    style.ShadowColor = {definition.ShadowColor[0], definition.ShadowColor[1], definition.ShadowColor[2], definition.ShadowColor[3]};
    style.ShadowOffset = {definition.ShadowOffset * scale, definition.ShadowOffset * scale};
    if (FAILED(text->SetFont(style))) return false;

    const float left = width - (definition.Right + definition.Width) * scale;
    float top = definition.Top * scale;
    const float rowHeight = definition.RowHeight * scale;
    const float labelWidth = definition.Width * scale - rowHeight;
    if (labelWidth <= 0.0f) return false;
    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    const bool isGamepad = !input || input->IsGamepadLastUsed();
    for (const ActionHint& hint : hints)
    {
        const auto label = std::ranges::find(kLabels, hint.Id, &HintLabel::Hint);
        if (label == std::end(kLabels)) return false;

        // 最後に使った装置の割り当てを出す。その装置に割り当てがない操作は行ごと出さない。
        if (!icons.HasActionIcon(hint.Input, isGamepad)) continue;
        m_Line = texts.GetText(label->Text);
        if (hint.IsHeld)
        {
            m_Line += texts.GetText(UiTextId::HudHintHoldSuffix);
        }
        if (FAILED(text->DrawStringInBox(m_Line, {left, top}, {labelWidth, rowHeight}, true))) return false;
        const Vector2 iconCenter{left + labelWidth + rowHeight * 0.5f, top + rowHeight * 0.5f};
        icons.DrawAction(hint.Input, isGamepad, iconCenter, rowHeight);
        top += (definition.RowHeight + definition.RowGap) * scale;
    }
    return true;
}
