#pragma once

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Input/InputActions.h"
#include "UI/UiTextData.h"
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

// HUD と各画面で同じ手元の操作アイコンを使う。操作提示ではキーボード・マウスの画像も描く。
class GamepadIcons final
{
public:
    bool Initialize(std::string& error);
    void Shutdown();
    void Draw(GamepadControl control, const DirectX::SimpleMath::Vector2& center, float size, float opacity = 1.0f);
    void Draw(KeyboardMouseControl control, const DirectX::SimpleMath::Vector2& center, float size, float opacity = 1.0f);
    bool DrawPrompts(TextRenderer& text, const TextStyle& style, std::span<const GamepadPrompt> prompts,
        const DirectX::SimpleMath::Vector2& position, const DirectX::SimpleMath::Vector2& size, bool isShadow = false);
    void DrawScreenPrompt(Renderer& renderer, const GamepadPrompt& prompt, float opacity = 1.0f);
    // 文中の !input(名前) を、最後に使った装置の画像に置き換えて横に並べる。未知の名前は原文のまま描いて報告する。
    bool DrawInputPrompts(TextRenderer& text, const TextStyle& style, const UiTextData& texts, std::span<const UiTextId> prompts,
        const DirectX::SimpleMath::Vector2& position, const DirectX::SimpleMath::Vector2& size, bool isShadow = false);
    void DrawInputScreenPrompt(Renderer& renderer, const UiTextData& texts, UiTextId prompt, float opacity = 1.0f);

private:
    // 提示文を分けた一片。Icon があれば画像、なければ Text を描く。
    struct PromptPiece
    {
        std::wstring Text;
        std::shared_ptr<const Texture> Icon;
        float Width = 0.0f;
    };
    void DrawTexture(const std::shared_ptr<const Texture>& texture, const DirectX::SimpleMath::Vector2& center, float size, float opacity);
    void AppendPromptPieces(const UiTextData& texts, UiTextId id, bool isGamepad);
    void AppendPromptText(std::wstring_view text, std::size_t promptStart);
    void ReportPromptError(UiTextId id, const std::string& message);

    std::array<std::shared_ptr<const Texture>, static_cast<std::size_t>(GamepadControl::Count)> m_Textures{};
    std::array<std::shared_ptr<const Texture>, static_cast<std::size_t>(KeyboardMouseControl::Count)> m_KeyboardMouseTextures{};
    std::unique_ptr<SpriteUI> m_Sprite;
    std::vector<float> m_LabelWidths;
    std::vector<PromptPiece> m_Pieces;
    std::vector<std::size_t> m_PromptEnds;
    // 同じ誤りを毎フレーム出さないよう、報告済みの文を覚える。
    std::vector<std::string> m_ReportedPromptErrors;
    float m_IconTextGapRatio = 0.0f;
    float m_PromptGapRatio = 0.0f;
    float m_ScreenPromptTopRatio = 0.0f;
    float m_ScreenPromptFontSize = 0.0f;
    float m_ScreenReferenceHeight = 0.0f;
};
