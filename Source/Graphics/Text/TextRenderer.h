#pragma once

#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite_3.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <string>
#include <string_view>
#include <vector>
#include <SimpleMath.h>

// 同梱フォントのファミリー。Noto Sans JP は Weight で Regular / Bold を選ぶ。
enum class FontName { NotoSansJP, MelodyLine };

/// 書体、文字サイズ、配置、色と影を指定する描画設定。
struct TextStyle
{
    FontName Font = FontName::NotoSansJP;
    float Size = 40.0f;
    DWRITE_FONT_WEIGHT Weight = DWRITE_FONT_WEIGHT_NORMAL;
    DWRITE_FONT_STYLE Style = DWRITE_FONT_STYLE_NORMAL;
    DWRITE_TEXT_ALIGNMENT Alignment = DWRITE_TEXT_ALIGNMENT_LEADING;
    D2D1_COLOR_F Color = D2D1::ColorF(D2D1::ColorF::White);
    D2D1_COLOR_F ShadowColor = D2D1::ColorF(D2D1::ColorF::Black);
    DirectX::SimpleMath::Vector2 ShadowOffset{2.0f, 2.0f};
};

/// 範囲は UTF-16 のコード単位。文字列全体の書式に対して一部だけ上書きする。
struct PartialTextStyle
{
    UINT32 Start = 0;
    UINT32 Length = 0;
    bool IsFontUsed = false;
    FontName Font = FontName::NotoSansJP;
    bool IsColorUsed = false;
    D2D1_COLOR_F Color = D2D1::ColorF(D2D1::ColorF::White);
};

/// Renderer が所有する文字描画機能。DirectWrite で書式を組み立て、Direct2D で描く。
/// 描画中の DrawString 呼び出しを蓄え、Game の文字パスで一括描画する。
/// SpriteUI と同じ左上原点、右が +X、下が +Y のピクセル座標を使用する。
class TextRenderer final
{
public:
    TextRenderer() = default;
    ~TextRenderer();
    TextRenderer(const TextRenderer&) = delete;
    TextRenderer& operator=(const TextRenderer&) = delete;

    HRESULT Initialize(IDXGISurface* surface);
    void Shutdown();
    /// テキストの描画先を作り直す前に、描画先・ブラシ・描画待ちの文字を解放する。フォントは保持する。
    void ReleaseRenderTarget();
    HRESULT RecreateRenderTarget(IDXGISurface* surface);
    void BeginFrame();
    HRESULT DrawPending(IDXGISurface* surface);

    /// 以後の提出に適用する。すでに提出した文字の書式は変更しない。
    HRESULT SetFont(const TextStyle& style);
    /// 以後の提出の位置へ足すピクセル数。BeginFrame で 0 に戻る。
    void SetOffset(const DirectX::SimpleMath::Vector2& offset) { m_Offset = offset; }
    HRESULT GetStringWidth(const std::wstring& text, float& outWidth);
    HRESULT DrawString(
        const std::wstring& text,
        const DirectX::SimpleMath::Vector2& position,
        bool isShadow = false);
    /// UTF-8 を UTF-16 へ変換する。描画と設定ファイルの読み込みで同じ変換を使う。
    static HRESULT ConvertUtf8(std::string_view text, std::wstring& outText);
    HRESULT DrawStringUtf8(
        std::string_view text,
        const DirectX::SimpleMath::Vector2& position,
        bool isShadow = false);
    /// 自動で折り返さずに文字を矩形の縦中央へ置き、はみ出す部分を切り取る。
    HRESULT DrawStringInBox(
        const std::wstring& text,
        const DirectX::SimpleMath::Vector2& position,
        const DirectX::SimpleMath::Vector2& size,
        bool isShadow = false);
    /// 指定された UTF-16 コード単位数まで表示する。境界がサロゲートペアの途中なら一文字手前で止める。
    HRESULT DrawStringPartial(
        const std::wstring& text,
        const DirectX::SimpleMath::Vector2& position,
        size_t visibleCodeUnits,
        bool isShadow = false,
        const std::vector<PartialTextStyle>& styles = {});

private:
    struct TextRequest
    {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> Layout;
        DirectX::SimpleMath::Vector2 Position;
        TextStyle Style;
        std::vector<PartialTextStyle> PartialStyles;
        bool IsShadow = false;
        D2D1_DRAW_TEXT_OPTIONS Options = D2D1_DRAW_TEXT_OPTIONS_NONE;
    };
    HRESULT LoadFonts();
    HRESULT CreateLayout(
        const std::wstring& text,
        const DirectX::SimpleMath::Vector2& size,
        Microsoft::WRL::ComPtr<IDWriteTextLayout>& layout);
    HRESULT DrawRequest(const TextRequest& request);

    Microsoft::WRL::ComPtr<IDWriteFactory5> m_WriteFactory;
    Microsoft::WRL::ComPtr<IDWriteFontCollection1> m_FontCollection;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> m_TextFormat;
    Microsoft::WRL::ComPtr<ID2D1Factory> m_DrawFactory;
    Microsoft::WRL::ComPtr<ID2D1RenderTarget> m_RenderTarget;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> m_Brush;
    DirectX::SimpleMath::Vector2 m_PixelSize{1.0f, 1.0f};
    TextStyle m_Style;
    DirectX::SimpleMath::Vector2 m_Offset{};
    std::vector<TextRequest> m_PendingText;
};
