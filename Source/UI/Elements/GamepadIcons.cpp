#include "UI/Elements/GamepadIcons.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iterator>
#include <utility>

#include "File/JsonData.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Text/TextRenderer.h"
#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr const char* kIconKeys[] =
    {
        "a", "b", "x", "y", "l", "r", "zl", "zr", "plus", "leftStick", "rightStick",
        "dpadVertical", "dpadHorizontal", "dpadAllDirections"
    };
    static_assert(std::size(kIconKeys) == static_cast<std::size_t>(GamepadControl::Count));
    constexpr const char* kDefinitionPath = "assets/settings/gamepad_icons.json";

    struct GamepadIconDefinition
    {
        std::array<std::string, std::size(kIconKeys)> TexturePaths;
        float IconTextGapRatio = 0.0f;
        float PromptGapRatio = 0.0f;
        float ScreenPromptTopRatio = 0.0f;
        float ScreenPromptFontSize = 0.0f;
        float ScreenReferenceHeight = 0.0f;
    };

    bool LoadGamepadIconDefinition(GamepadIconDefinition& outDefinition, std::string& error)
    {
        const std::string path = kDefinitionPath;
        try
        {
            const nlohmann::json document = JsonData::LoadAsset(path);
            JsonData::CheckKeys(document, {"formatVersion", "textureDirectory", "textures", "iconTextGapRatio", "promptGapRatio",
                "screenPromptTopRatio", "screenPromptFontSize", "screenReferenceHeight"}, true, path);
            JsonData::RequireFormatVersion(document, 1, path);
            GamepadIconDefinition definition;
            std::string directory;
            JsonData::Read(document, "textureDirectory", directory, path);
            if (directory.empty())
            {
                JsonData::Fail(path + ".textureDirectory", "must not be empty.");
            }
            JsonData::ReadNonNegative(document, "iconTextGapRatio", definition.IconTextGapRatio, path);
            JsonData::ReadNonNegative(document, "promptGapRatio", definition.PromptGapRatio, path);
            JsonData::ReadNonNegative(document, "screenPromptTopRatio", definition.ScreenPromptTopRatio, path);
            JsonData::ReadPositive(document, "screenPromptFontSize", definition.ScreenPromptFontSize, path);
            JsonData::ReadPositive(document, "screenReferenceHeight", definition.ScreenReferenceHeight, path);
            if (definition.ScreenPromptTopRatio + definition.ScreenPromptFontSize / definition.ScreenReferenceHeight > 1.0f)
            {
                JsonData::Fail(path + ".screenPromptTopRatio", "the prompt must fit the reference height.");
            }

            const std::string texturesPath = path + ".textures";
            const nlohmann::json& textures = JsonData::Object(document, "textures", path);
            JsonData::CheckKeys(textures, std::span<const char* const>(kIconKeys), true, texturesPath);
            for (std::size_t index = 0; index < definition.TexturePaths.size(); ++index)
            {
                const char* key = kIconKeys[index];
                std::string filename;
                JsonData::Read(textures, key, filename, texturesPath);
                if (filename.empty())
                {
                    JsonData::Fail(texturesPath + "." + key, "must not be empty.");
                }
                definition.TexturePaths[index] = directory + "/" + filename;
            }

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
    for (std::size_t index = 0; index < loadedTextures.size(); ++index)
    {
        loadedTextures[index] = resources->LoadTexture(definition.TexturePaths[index], error);
        if (!loadedTextures[index])
        {
            const std::string keyPath = std::string(kDefinitionPath) + ".textures." + kIconKeys[index];
            error = JsonData::DescribeError(keyPath, error);
            return false;
        }
    }

    std::unique_ptr<SpriteUI> sprite = std::make_unique<SpriteUI>();
    if (!sprite->Initialize(loadedTextures.front(), error)) return false;
    m_Textures = std::move(loadedTextures);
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
}

void GamepadIcons::Draw(GamepadControl control, const Vector2& center, float size, float opacity)
{
    const std::size_t index = static_cast<std::size_t>(control);
    if (!m_Sprite || index >= m_Textures.size() || !m_Textures[index]) return;
    if (!m_Sprite->SetSize({size, size}) || !m_Sprite->SetColor({1.0f, 1.0f, 1.0f, opacity})) return;
    m_Sprite->SetTexture(m_Textures[index]);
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
