#pragma once

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Input/InputActions.h"
#include "UI/UiTextData.h"
#include "UI/Elements/SpriteUI.h"

class Renderer;
class TextRenderer;
struct TextStyle;

/// HUD と各画面で同じ手元の操作アイコンを使う。操作提示ではキーボード・マウスの画像も描く。
class GamepadIcons final
{
public:
    bool Initialize(std::string& error);
    void Shutdown();
    void Draw(GamepadControl control, const DirectX::SimpleMath::Vector2& center, float size, float opacity = 1.0f);
    void Draw(KeyboardMouseControl control, const DirectX::SimpleMath::Vector2& center, float size, float opacity = 1.0f);
    /// 最後に使った入力機器向けに、操作名へ割り当てられた最初の画像を描く。入力機器が不明ならゲームパッドを使う。
    void DrawInput(std::string_view inputName, const DirectX::SimpleMath::Vector2& center, float size, float opacity = 1.0f);
    /// 文中の !input(名前) を、使用中の入力機器に対応する画像に置き換えて横に並べる。不明な名前や閉じ括弧のない指定は原文を描き、ログに残す。
    bool DrawInputPrompts(TextRenderer& text, const TextStyle& style, const UiTextData& texts, std::span<const UiTextId> prompts,
        const DirectX::SimpleMath::Vector2& position, const DirectX::SimpleMath::Vector2& size, bool isShadow = false);
    void DrawInputScreenPrompt(Renderer& renderer, const UiTextData& texts, UiTextId prompt, float opacity = 1.0f);
    /// 割り当てられた入力の画像。value が 0 か画像がなければ描かず false。
    bool DrawBinding(BindingDevice device, std::uint32_t value, const DirectX::SimpleMath::Vector2& center, float size, float opacity = 1.0f);
    /// 操作の今の割り当てを描く。キーボード側はマウスの割り当てを優先する。割り当てがなければ描かず false。
    bool DrawAction(InputAction action, bool isGamepad, const DirectX::SimpleMath::Vector2& center, float size, float opacity = 1.0f);
    bool HasActionIcon(InputAction action, bool isGamepad);

private:
    std::shared_ptr<const Texture> FindBindingTexture(BindingDevice device, std::uint32_t value);
    // 操作の割り当て画像。固定の移動は WASD と左スティック。
    std::shared_ptr<const Texture> FindActionTexture(InputAction action, bool isGamepad);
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
    // 割り当ての画像は変更で何でも選べるため、初めて描くときに読む。
    std::array<std::unordered_map<std::uint32_t, std::shared_ptr<const Texture>>, static_cast<std::size_t>(BindingDevice::Count)> m_BindingTextures;
    std::unique_ptr<SpriteUI> m_Sprite;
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
