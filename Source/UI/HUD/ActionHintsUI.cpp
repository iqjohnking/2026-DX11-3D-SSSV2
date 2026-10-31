#include "UI/HUD/ActionHintsUI.h"

#include <algorithm>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Text/TextRenderer.h"

#include "UI/HUD/ActionHintsDataLoader.h"

bool ActionHintsUI::Initialize(std::string& error)
{
    m_IsInitialized = ActionHintsDataLoader::Load(m_Definition, error);
    return m_IsInitialized;
}

void ActionHintsUI::AppendBinding(const InputBindingSource& source)
{
    if (source.Source == InputSource::Keys)
    {
        m_Line += source.Keys;
        return;
    }
    const std::size_t index = static_cast<std::size_t>(source.Source) - static_cast<std::size_t>(InputSource::Space);
    if (index < m_Definition.InputNames.size())
    {
        m_Line += m_Definition.InputNames[index];
    }
}

bool ActionHintsUI::Draw(Renderer& renderer, const InputActions& input, std::span<const ActionHint> hints)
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
    for (const ActionHint& hint : hints)
    {
        const std::size_t index = static_cast<std::size_t>(hint.Id);
        if (index >= definition.Labels.size()) return false;

        input.GetBindingSources(hint.Input, m_Sources);
        if (m_Sources.empty())
        {
            continue;
        }
        m_Line = definition.Labels[index];
        m_Line += definition.BindingPrefix;
        for (std::size_t i = 0; i < m_Sources.size(); ++i)
        {
            if (i > 0)
            {
                m_Line += definition.BindingSeparator;
            }
            AppendBinding(m_Sources[i]);
        }
        m_Line += definition.BindingSuffix;
        if (hint.IsHeld)
        {
            m_Line += definition.HoldSuffix;
        }
        if (FAILED(text->DrawStringInBox(m_Line, {left, top},
            {definition.Width * scale, definition.RowHeight * scale}, true))) return false;
        top += (definition.RowHeight + definition.RowGap) * scale;
    }
    return true;
}
