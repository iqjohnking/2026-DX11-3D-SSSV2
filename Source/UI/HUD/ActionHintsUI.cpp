#include "UI/HUD/ActionHintsUI.h"

#include <algorithm>
#include <memory>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Text/TextRenderer.h"

#include "UI/Elements/GamepadIcons.h"
#include "UI/HUD/ActionHintsDataLoader.h"

using namespace DirectX::SimpleMath;

bool ActionHintsUI::Initialize(std::string& error)
{
    m_IsInitialized = ActionHintsDataLoader::Load(m_Definition, error);
    return m_IsInitialized;
}

bool ActionHintsUI::Draw(Renderer& renderer, GamepadIcons& icons, std::span<const ActionHint> hints)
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
        const std::size_t index = static_cast<std::size_t>(hint.Id);
        if (index >= definition.Labels.size()) return false;
        if (definition.Labels[index].empty()) continue;

        // 最後に使った装置の割り当てを出す。その装置に割り当てがない操作は行ごと出さない。
        const std::optional<GamepadControl> control = InputActions::GetGamepadHintControl(hint.Input);
        const std::optional<KeyboardMouseControl> key = InputActions::GetKeyboardMouseHintControl(hint.Input);
        if (isGamepad ? !control : !key) continue;
        m_Line = definition.Labels[index];
        if (hint.IsHeld)
        {
            m_Line += definition.HoldSuffix;
        }
        if (FAILED(text->DrawStringInBox(m_Line, {left, top}, {labelWidth, rowHeight}, true))) return false;
        const Vector2 iconCenter{left + labelWidth + rowHeight * 0.5f, top + rowHeight * 0.5f};
        if (isGamepad)
        {
            icons.Draw(control.value(), iconCenter, rowHeight);
        }
        else
        {
            icons.Draw(key.value(), iconCenter, rowHeight);
        }
        top += (definition.RowHeight + definition.RowGap) * scale;
    }
    return true;
}
