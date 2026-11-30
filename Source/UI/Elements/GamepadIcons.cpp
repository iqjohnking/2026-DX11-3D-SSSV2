#include "UI/Elements/GamepadIcons.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iterator>
#include <utility>

#include <Windows.h>

#include "File/JsonData.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Text/TextRenderer.h"
#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr const char* kIconKeys[] =
    {
        "faceDown", "faceRight", "faceLeft", "faceUp", "l", "r", "zl", "zr", "plus", "leftStick", "rightStick",
        "dpadVertical", "dpadHorizontal", "dpadAllDirections"
    };
    static_assert(std::size(kIconKeys) == static_cast<std::size_t>(GamepadControl::Count));
    constexpr const char* kKeyboardMouseIconKeys[] =
    {
        "enter", "escape", "arrowUp", "arrowDown", "arrowLeft", "arrowRight", "arrowKeys", "wasd", "q", "e", "r", "t", "h", "space", "shift", "mouseLeft", "mouseRight"
    };
    static_assert(std::size(kKeyboardMouseIconKeys) == static_cast<std::size_t>(KeyboardMouseControl::Count));
    constexpr const char* kDefinitionPath = "assets/settings/gamepad_icons.json";
    constexpr std::wstring_view kInputMarker = L"!input(";

    struct GamepadIconDefinition
    {
        std::array<std::string, std::size(kIconKeys)> TexturePaths;
        std::array<std::string, std::size(kKeyboardMouseIconKeys)> KeyboardMouseTexturePaths;
        float IconTextGapRatio = 0.0f;
        float PromptGapRatio = 0.0f;
        float ScreenPromptTopRatio = 0.0f;
        float ScreenPromptFontSize = 0.0f;
        float ScreenReferenceHeight = 0.0f;
    };

    void ReadTexturePaths(const nlohmann::json& document, const char* key, std::span<const char* const> iconKeys,
        std::span<std::string> outPaths, const std::string& path)
    {
        const std::string texturesPath = path + "." + key;
        const nlohmann::json& textures = JsonData::Object(document, key, path);
        JsonData::CheckKeys(textures, iconKeys, true, texturesPath);
        for (std::size_t index = 0; index < outPaths.size(); ++index)
        {
            JsonData::Read(textures, iconKeys[index], outPaths[index], texturesPath);
            if (outPaths[index].empty())
            {
                JsonData::Fail(texturesPath + "." + iconKeys[index], "must not be empty.");
            }
        }
    }

    bool LoadTextures(ResourceManager& resources, std::span<const std::string> paths, const char* key,
        std::span<const char* const> iconKeys, std::span<std::shared_ptr<const Texture>> outTextures, std::string& error)
    {
        for (std::size_t index = 0; index < outTextures.size(); ++index)
        {
            outTextures[index] = resources.LoadTexture(paths[index], error);
            if (!outTextures[index])
            {
                const std::string keyPath = std::string(kDefinitionPath) + "." + key + "." + iconKeys[index];
                error = JsonData::DescribeError(keyPath, error);
                return false;
            }
        }
        return true;
    }

    bool LoadGamepadIconDefinition(GamepadIconDefinition& outDefinition, std::string& error)
    {
        const std::string path = kDefinitionPath;
        try
        {
            const nlohmann::json document = JsonData::LoadAsset(path);
            JsonData::CheckKeys(document, {"formatVersion", "textures", "keyboardMouseTextures", "iconTextGapRatio", "promptGapRatio",
                "screenPromptTopRatio", "screenPromptFontSize", "screenReferenceHeight"}, true, path);
            JsonData::RequireFormatVersion(document, 1, path);
            GamepadIconDefinition definition;
            JsonData::ReadNonNegative(document, "iconTextGapRatio", definition.IconTextGapRatio, path);
            JsonData::ReadNonNegative(document, "promptGapRatio", definition.PromptGapRatio, path);
            JsonData::ReadNonNegative(document, "screenPromptTopRatio", definition.ScreenPromptTopRatio, path);
            JsonData::ReadPositive(document, "screenPromptFontSize", definition.ScreenPromptFontSize, path);
            JsonData::ReadPositive(document, "screenReferenceHeight", definition.ScreenReferenceHeight, path);
            if (definition.ScreenPromptTopRatio + definition.ScreenPromptFontSize / definition.ScreenReferenceHeight > 1.0f)
            {
                JsonData::Fail(path + ".screenPromptTopRatio", "the prompt must fit the reference height.");
            }

            ReadTexturePaths(document, "textures", kIconKeys, definition.TexturePaths, path);
            ReadTexturePaths(document, "keyboardMouseTextures", kKeyboardMouseIconKeys, definition.KeyboardMouseTexturePaths, path);

            outDefinition = std::move(definition);
            return true;
        }
        catch (const std::exception& exception)
        {
            error = exception.what();
            return false;
        }
    }
}

bool GamepadIcons::Initialize(std::string& error)
{
    GamepadIconDefinition definition;
    if (!LoadGamepadIconDefinition(definition, error)) return false;

    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }

    std::array<std::shared_ptr<const Texture>, std::size(kIconKeys)> loadedTextures;
    std::array<std::shared_ptr<const Texture>, std::size(kKeyboardMouseIconKeys)> loadedKeyboardMouseTextures;
    if (!LoadTextures(*resources, definition.TexturePaths, "textures", kIconKeys, loadedTextures, error) ||
        !LoadTextures(*resources, definition.KeyboardMouseTexturePaths, "keyboardMouseTextures", kKeyboardMouseIconKeys,
            loadedKeyboardMouseTextures, error)) return false;

    std::unique_ptr<SpriteUI> sprite = std::make_unique<SpriteUI>();
    if (!sprite->Initialize(loadedTextures.front(), error)) return false;
    m_Textures = std::move(loadedTextures);
    m_KeyboardMouseTextures = std::move(loadedKeyboardMouseTextures);
    m_Sprite = std::move(sprite);
    m_IconTextGapRatio = definition.IconTextGapRatio;
    m_PromptGapRatio = definition.PromptGapRatio;
    m_ScreenPromptTopRatio = definition.ScreenPromptTopRatio;
    m_ScreenPromptFontSize = definition.ScreenPromptFontSize;
    m_ScreenReferenceHeight = definition.ScreenReferenceHeight;
    return true;
}

void GamepadIcons::Shutdown()
{
    m_Sprite.reset();
    m_Textures = {};
    m_KeyboardMouseTextures = {};
}

void GamepadIcons::Draw(GamepadControl control, const Vector2& center, float size, float opacity)
{
    const std::size_t index = static_cast<std::size_t>(control);
    if (index >= m_Textures.size()) return;
    DrawTexture(m_Textures[index], center, size, opacity);
}

void GamepadIcons::Draw(KeyboardMouseControl control, const Vector2& center, float size, float opacity)
{
    const std::size_t index = static_cast<std::size_t>(control);
    if (index >= m_KeyboardMouseTextures.size()) return;
    DrawTexture(m_KeyboardMouseTextures[index], center, size, opacity);
}

void GamepadIcons::DrawTexture(const std::shared_ptr<const Texture>& texture, const Vector2& center, float size, float opacity)
{
    if (!m_Sprite || !texture) return;
    if (!m_Sprite->SetSize({size, size}) || !m_Sprite->SetColor({1.0f, 1.0f, 1.0f, opacity})) return;
    m_Sprite->SetTexture(texture);
    m_Sprite->GetTransform().SetPosition({center.x, center.y, 0.0f});
    m_Sprite->Draw();
}

bool GamepadIcons::DrawPrompts(TextRenderer& text, const TextStyle& style, std::span<const GamepadPrompt> prompts,
    const Vector2& position, const Vector2& size, bool isShadow)
{
    if (prompts.empty() || size.x <= 0.0f || size.y <= 0.0f) return false;
    TextStyle drawStyle = style;
    drawStyle.Alignment = DWRITE_TEXT_ALIGNMENT_LEADING;
    if (FAILED(text.SetFont(drawStyle))) return false;

    float iconSize = std::min(style.Size, size.y);
    float iconTextGap = iconSize * m_IconTextGapRatio;
    float promptGap = iconSize * m_PromptGapRatio;
    float width = promptGap * static_cast<float>(prompts.size() - 1);
    m_LabelWidths.resize(prompts.size());
    for (std::size_t index = 0; index < prompts.size(); ++index)
    {
        const GamepadPrompt& prompt = prompts[index];
        float& labelWidth = m_LabelWidths[index];
        if (FAILED(text.GetStringWidth(prompt.Label, labelWidth))) return false;
        width += labelWidth + iconSize + iconTextGap;
        if (prompt.SecondControl)
        {
            width += iconSize;
        }
    }

    if (width > size.x)
    {
        const float scale = size.x / width;
        drawStyle.Size *= scale;
        if (FAILED(text.SetFont(drawStyle))) return false;
        iconSize *= scale;
        iconTextGap *= scale;
        promptGap *= scale;
        for (float& labelWidth : m_LabelWidths)
        {
            labelWidth *= scale;
        }
        width = size.x;
    }

    float x = position.x + (size.x - width) * 0.5f;
    const float centerY = position.y + size.y * 0.5f;
    for (std::size_t index = 0; index < prompts.size(); ++index)
    {
        const GamepadPrompt& prompt = prompts[index];
        Draw(prompt.Control, {x + iconSize * 0.5f, centerY}, iconSize, style.Color.a);
        x += iconSize;
        if (prompt.SecondControl)
        {
            Draw(prompt.SecondControl.value(), {x + iconSize * 0.5f, centerY}, iconSize, style.Color.a);
            x += iconSize;
        }
        x += iconTextGap;
        const float labelWidth = m_LabelWidths[index];
        if (FAILED(text.DrawStringInBox(prompt.Label, {x, position.y}, {std::ceil(labelWidth), size.y}, isShadow))) return false;
        x += labelWidth + promptGap;
    }
    return true;
}

void GamepadIcons::DrawScreenPrompt(Renderer& renderer, const GamepadPrompt& prompt, float opacity)
{
    TextRenderer* text = renderer.GetTextRenderer();
    if (!text || m_ScreenReferenceHeight <= 0.0f || opacity <= 0.0f) return;
    const float height = static_cast<float>(renderer.GetHeight());
    TextStyle style;
    style.Size = m_ScreenPromptFontSize * height / m_ScreenReferenceHeight;
    style.Color.a = opacity;
    style.ShadowColor.a = opacity;
    DrawPrompts(*text, style, std::span<const GamepadPrompt>(&prompt, 1),
        {0.0f, height * m_ScreenPromptTopRatio}, {static_cast<float>(renderer.GetWidth()), style.Size}, true);
}

void GamepadIcons::ReportPromptError(UiTextId id, const std::string& message)
{
    const std::string report = UiTextLoader::GetEntryPath(id) + ": " + message;
    if (std::find(m_ReportedPromptErrors.begin(), m_ReportedPromptErrors.end(), report) != m_ReportedPromptErrors.end()) return;
    m_ReportedPromptErrors.push_back(report);
    OutputDebugStringA((report + "\n").c_str());
}

void GamepadIcons::AppendPromptText(std::wstring_view text, std::size_t promptStart)
{
    if (text.empty()) return;
    if (m_Pieces.size() > promptStart && !m_Pieces.back().Icon)
    {
        m_Pieces.back().Text += text;
        return;
    }
    m_Pieces.push_back({std::wstring(text), nullptr, 0.0f});
}

void GamepadIcons::AppendPromptPieces(const UiTextData& texts, UiTextId id, bool isGamepad)
{
    const std::wstring& source = texts.GetText(id);
    const std::size_t promptStart = m_Pieces.size();
    std::size_t start = 0;
    while (start < source.size())
    {
        const std::size_t marker = source.find(kInputMarker, start);
        if (marker == std::wstring::npos)
        {
            AppendPromptText(std::wstring_view(source).substr(start), promptStart);
            break;
        }
        const std::size_t nameStart = marker + kInputMarker.size();
        const std::size_t close = source.find(L')', nameStart);
        if (close == std::wstring::npos)
        {
            ReportPromptError(id, "!input( has no closing ')'.");
            AppendPromptText(std::wstring_view(source).substr(start), promptStart);
            break;
        }
        AppendPromptText(std::wstring_view(source).substr(start, marker - start), promptStart);
        start = close + 1;

        // 提示名は ASCII だけ。ほかの文字を含む名前は未知として扱う。
        std::string name;
        bool isAscii = true;
        for (std::size_t index = nameStart; index < close; ++index)
        {
            isAscii = isAscii && source[index] < 0x80;
            name.push_back(static_cast<char>(source[index]));
        }
        const std::optional<InputHint> hint = isAscii ? InputActions::GetInputHint(name) : std::nullopt;
        if (!hint)
        {
            ReportPromptError(id, "unknown input name '" + (isAscii ? name : std::string("(non-ASCII)")) + "'.");
            AppendPromptText(std::wstring_view(source).substr(marker, start - marker), promptStart);
            continue;
        }
        const std::size_t count = isGamepad ? hint->GamepadCount : hint->KeyboardMouseCount;
        for (std::size_t index = 0; index < count; ++index)
        {
            const std::shared_ptr<const Texture>& icon = isGamepad ?
                m_Textures[static_cast<std::size_t>(hint->Gamepad[index])] :
                m_KeyboardMouseTextures[static_cast<std::size_t>(hint->KeyboardMouse[index])];
            // 戻るとポーズが同じ Esc になるときなど、隣り合う同じ画像は 1 枚にする。
            if (!icon || (m_Pieces.size() > promptStart && m_Pieces.back().Icon == icon)) continue;
            m_Pieces.push_back({std::wstring(), icon, 0.0f});
        }
    }
}

bool GamepadIcons::DrawInputPrompts(TextRenderer& text, const TextStyle& style, const UiTextData& texts,
    std::span<const UiTextId> prompts, const Vector2& position, const Vector2& size, bool isShadow)
{
    if (prompts.empty() || size.x <= 0.0f || size.y <= 0.0f) return false;
    TextStyle drawStyle = style;
    drawStyle.Alignment = DWRITE_TEXT_ALIGNMENT_LEADING;
    if (FAILED(text.SetFont(drawStyle))) return false;

    const std::shared_ptr<InputActions> input = InputActions::GetInstance();
    const bool isGamepad = !input || input->IsGamepadLastUsed();
    m_Pieces.clear();
    m_PromptEnds.clear();
    for (const UiTextId id : prompts)
    {
        AppendPromptPieces(texts, id, isGamepad);
        m_PromptEnds.push_back(m_Pieces.size());
    }

    float iconSize = std::min(style.Size, size.y);
    float promptGap = iconSize * m_PromptGapRatio;
    float width = promptGap * static_cast<float>(prompts.size() - 1);
    for (PromptPiece& piece : m_Pieces)
    {
        if (piece.Icon)
        {
            width += iconSize;
            continue;
        }
        if (FAILED(text.GetStringWidth(piece.Text, piece.Width))) return false;
        width += piece.Width;
    }

    if (width > size.x)
    {
        const float scale = size.x / width;
        drawStyle.Size *= scale;
        if (FAILED(text.SetFont(drawStyle))) return false;
        iconSize *= scale;
        promptGap *= scale;
        for (PromptPiece& piece : m_Pieces)
        {
            piece.Width *= scale;
        }
        width = size.x;
    }

    float x = position.x + (size.x - width) * 0.5f;
    const float centerY = position.y + size.y * 0.5f;
    std::size_t pieceIndex = 0;
    for (const std::size_t promptEnd : m_PromptEnds)
    {
        for (; pieceIndex < promptEnd; ++pieceIndex)
        {
            const PromptPiece& piece = m_Pieces[pieceIndex];
            if (piece.Icon)
            {
                DrawTexture(piece.Icon, {x + iconSize * 0.5f, centerY}, iconSize, style.Color.a);
                x += iconSize;
                continue;
            }
            if (FAILED(text.DrawStringInBox(piece.Text, {x, position.y}, {std::ceil(piece.Width), size.y}, isShadow))) return false;
            x += piece.Width;
        }
        x += promptGap;
    }
    return true;
}

void GamepadIcons::DrawInputScreenPrompt(Renderer& renderer, const UiTextData& texts, UiTextId prompt, float opacity)
{
    TextRenderer* text = renderer.GetTextRenderer();
    if (!text || m_ScreenReferenceHeight <= 0.0f || opacity <= 0.0f) return;
    const float height = static_cast<float>(renderer.GetHeight());
    TextStyle style;
    style.Size = m_ScreenPromptFontSize * height / m_ScreenReferenceHeight;
    style.Color.a = opacity;
    style.ShadowColor.a = opacity;
    DrawInputPrompts(*text, style, texts, std::span<const UiTextId>(&prompt, 1),
        {0.0f, height * m_ScreenPromptTopRatio}, {static_cast<float>(renderer.GetWidth()), style.Size}, true);
}
