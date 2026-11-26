#pragma once

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "Input/InputActions.h"
#include "UI/Elements/SpriteUI.h"

class Renderer;
class TextRenderer;
struct TextStyle;

struct GamepadPrompt
{
    const std::wstring& Label;
    GamepadControl Control;
    std::optional<GamepadControl> SecondControl{};
};

// HUD と各画面で同じ手元の操作アイコンを使う。
class GamepadIcons final
{
public:
    bool Initialize(std::string& error);
    void Shutdown();
    void Draw(GamepadControl control, const DirectX::SimpleMath::Vector2& center, float size, float opacity = 1.0f);
    bool DrawPrompts(TextRenderer& text, const TextStyle& style, std::span<const GamepadPrompt> prompts,
        const DirectX::SimpleMath::Vector2& position, const DirectX::SimpleMath::Vector2& size, bool isShadow = false);
    void DrawScreenPrompt(Renderer& renderer, const GamepadPrompt& prompt, float opacity = 1.0f);

private:
    std::array<std::shared_ptr<const Texture>, static_cast<std::size_t>(GamepadControl::Count)> m_Textures{};
    std::unique_ptr<SpriteUI> m_Sprite;
    std::vector<float> m_LabelWidths;
    float m_IconTextGapRatio = 0.0f;
    float m_PromptGapRatio = 0.0f;
    float m_ScreenPromptTopRatio = 0.0f;
    float m_ScreenPromptFontSize = 0.0f;
    float m_ScreenReferenceHeight = 0.0f;
};
