#include "Graphics/Text/TextRenderer.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "Math/MathUtil.h"

#include "File/AssetPath.h"

using Microsoft::WRL::ComPtr;
using DirectX::SimpleMath::Vector2;

namespace
{
const wchar_t* GetFontFamily(FontName font)
{
    switch (font)
    {
    case FontName::NotoSansJP: return L"Noto Sans JP";
    case FontName::MelodyLine: return L"MelodyLineFree";
    default: return nullptr;
    }
}

bool IsValidColor(const D2D1_COLOR_F& color)
{
    const float channels[] = {color.r, color.g, color.b, color.a};
    return std::all_of(
        std::begin(channels),
        std::end(channels),
        [](float value)
    {
        return std::isfinite(value) && value >= 0.0f && value <= 1.0f;
    });
}
}

// ===== 準備 =====

TextRenderer::~TextRenderer()
{
    Shutdown();
}

HRESULT TextRenderer::Initialize(IDXGISurface* surface)
{
    if (!surface)
    {
        return E_POINTER;
    }
    Shutdown();
    HRESULT result = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, m_DrawFactory.GetAddressOf());
    if (SUCCEEDED(result))
    {
        result = DWriteCreateFactory(
            DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory5),
            reinterpret_cast<IUnknown**>(m_WriteFactory.GetAddressOf()));
    }
    if (SUCCEEDED(result))
    {
        result = LoadFonts();
    }
    if (SUCCEEDED(result))
    {
        result = SetFont(TextStyle{});
    }
    if (SUCCEEDED(result))
    {
        result = RecreateRenderTarget(surface);
    }
    if (FAILED(result))
    {
        Shutdown();
    }
    return result;
}

HRESULT TextRenderer::SetFont(const TextStyle& style)
{
    if (!m_WriteFactory || !m_FontCollection)
    {
        return E_UNEXPECTED;
    }
    const wchar_t* family = GetFontFamily(style.Font);
    if (!family || !std::isfinite(style.Size) || style.Size <= 0.0f ||
        !MathUtil::IsFinite(style.ShadowOffset) || !IsValidColor(style.Color) || !IsValidColor(style.ShadowColor))
    {
        return E_INVALIDARG;
    }
    UINT32 familyIndex = 0;
    BOOL exists = FALSE;
    HRESULT result = m_FontCollection->FindFamilyName(family, &familyIndex, &exists);
    if (FAILED(result) || !exists)
    {
        if (FAILED(result))
        {
            return result;
        }
        return DWRITE_E_NOFONT;
    }
    // 書式が同じなら作成済みの TextFormat を使い、色と影だけを更新する。
    if (m_TextFormat && style.Font == m_Style.Font && style.Size == m_Style.Size &&
        style.Weight == m_Style.Weight && style.Style == m_Style.Style && style.Alignment == m_Style.Alignment)
    {
        m_Style = style;
        return S_OK;
    }
    ComPtr<IDWriteTextFormat> format;
    result = m_WriteFactory->CreateTextFormat(
        family,
        m_FontCollection.Get(),
        style.Weight,
        style.Style,
        DWRITE_FONT_STRETCH_NORMAL,
        style.Size,
        L"ja-jp",
        format.GetAddressOf());
    if (SUCCEEDED(result))
    {
        result = format->SetTextAlignment(style.Alignment);
    }
    if (FAILED(result))
    {
        return result;
    }
    m_TextFormat = std::move(format);
    m_Style = style;
    return S_OK;
}

// ===== 毎フレーム =====

void TextRenderer::BeginFrame()
{
    m_PendingText.clear();
    m_Offset = {};
}

HRESULT TextRenderer::DrawString(const std::wstring& text, const Vector2& position, bool isShadow)
{
    if (!MathUtil::IsFinite(position))
    {
        return E_INVALIDARG;
    }
    TextRequest request{};
    HRESULT result = CreateLayout(text, m_PixelSize, request.Layout);
    if (FAILED(result))
    {
        return result;
    }
    request.Position = position + m_Offset;
    request.Style = m_Style;
    request.IsShadow = isShadow;
    m_PendingText.push_back(std::move(request));
    return S_OK;
}

HRESULT TextRenderer::DrawStringUtf8(std::string_view text, const Vector2& position, bool isShadow)
{
    std::wstring wideText;
    const HRESULT result = ConvertUtf8(text, wideText);
    if (FAILED(result))
    {
        return result;
    }
    return DrawString(wideText, position, isShadow);
}

HRESULT TextRenderer::DrawStringInBox(
    const std::wstring& text,
    const Vector2& position,
    const Vector2& size,
    bool isShadow)
{
    if (!MathUtil::IsFinite(position))
    {
        return E_INVALIDARG;
    }
    TextRequest request{};
    HRESULT result = CreateLayout(text, size, request.Layout);
    if (SUCCEEDED(result))
    {
        result = request.Layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    if (SUCCEEDED(result))
    {
        result = request.Layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    if (FAILED(result))
    {
        return result;
    }
    request.Position = position + m_Offset;
    request.Style = m_Style;
    request.IsShadow = isShadow;
    request.Options = D2D1_DRAW_TEXT_OPTIONS_CLIP;
    m_PendingText.push_back(std::move(request));
    return S_OK;
}

HRESULT TextRenderer::DrawStringPartial(
    const std::wstring& text,
    const Vector2& position,
    size_t visibleCodeUnits,
    bool isShadow,
    const std::vector<PartialTextStyle>& styles)
{
    if (!MathUtil::IsFinite(position))
    {
        return E_INVALIDARG;
    }
    size_t count = (std::min)(visibleCodeUnits, text.size());
    // UTF-16 のサロゲートペアの途中を表示して、文字を壊さない。
    if (count > 0 && count < text.size() && text[count - 1] >= 0xD800 && text[count - 1] <= 0xDBFF &&
        text[count] >= 0xDC00 && text[count] <= 0xDFFF)
    {
        --count;
    }
    TextRequest request{};
    HRESULT result = CreateLayout(text.substr(0, count), m_PixelSize, request.Layout);
    if (FAILED(result))
    {
        return result;
    }
    for (PartialTextStyle style : styles)
    {
        if (style.Start >= count || style.Length == 0)
        {
            continue;
        }
        style.Length = (std::min)(style.Length, static_cast<UINT32>(count - style.Start));
        if ((style.IsFontUsed && !GetFontFamily(style.Font)) || (style.IsColorUsed && !IsValidColor(style.Color)))
        {
            return E_INVALIDARG;
        }
        if (style.IsFontUsed)
        {
            result = request.Layout->SetFontFamilyName(GetFontFamily(style.Font), {style.Start, style.Length});
            if (FAILED(result))
            {
                return result;
            }
        }
        request.PartialStyles.push_back(style);
    }
    request.Position = position + m_Offset;
    request.Style = m_Style;
    request.IsShadow = isShadow;
    m_PendingText.push_back(std::move(request));
    return S_OK;
}

HRESULT TextRenderer::DrawPending(IDXGISurface* surface)
{
    if (m_PendingText.empty())
    {
        return S_OK;
    }
    if (!m_RenderTarget)
    {
        // 描画先を失った場合だけ再作成する。通常フレームでは資源を作り直さない。
        // 提出済み Layout は GPU 資源を持たないため、一時的に退避できる。
        std::vector<TextRenderer::TextRequest> pending = std::move(m_PendingText);
        const HRESULT result = RecreateRenderTarget(surface);
        m_PendingText = std::move(pending);
        if (FAILED(result))
        {
            m_PendingText.clear();
            return result;
        }
    }
    m_RenderTarget->BeginDraw();
    HRESULT drawResult = S_OK;
    for (const TextRenderer::TextRequest& request : m_PendingText)
    {
        drawResult = DrawRequest(request);
        if (FAILED(drawResult))
        {
            break;
        }
    }
    const HRESULT endResult = m_RenderTarget->EndDraw();
    m_PendingText.clear();
    if (endResult == D2DERR_RECREATE_TARGET)
    {
        ReleaseRenderTarget();
    }
    if (FAILED(endResult))
    {
        return endResult;
    }
    return drawResult;
}

// ===== 終了 =====

void TextRenderer::Shutdown()
{
    ReleaseRenderTarget();
    m_TextFormat.Reset();
    m_FontCollection.Reset();
    m_WriteFactory.Reset();
    m_DrawFactory.Reset();
}

// ===== 細部 =====

HRESULT TextRenderer::LoadFonts()
{
    // モデルと同じ素材ルートを使い、作業フォルダーには依存しない。
    std::string fontDirectory, error;
    if (!AssetPath::Resolve("assets/font", fontDirectory, error))
    {
        OutputDebugStringA((error + "\n").c_str());
        return E_FAIL;
    }
    const std::filesystem::path directory = std::filesystem::path(std::u8string(fontDirectory.begin(), fontDirectory.end()));
    constexpr const wchar_t* files[] =
    {
        L"NotoSansJP-Regular.otf", L"NotoSansJP-Bold.otf", L"MelodyLine-free.otf"
    };
    ComPtr<IDWriteFontSetBuilder1> builder;
    HRESULT result = m_WriteFactory->CreateFontSetBuilder(builder.GetAddressOf());
    if (FAILED(result))
    {
        return result;
    }
    for (const wchar_t* file : files)
    {
        ComPtr<IDWriteFontFile> fontFile;
        result = m_WriteFactory->CreateFontFileReference(
            (directory / file).c_str(),
            nullptr,
            fontFile.GetAddressOf());
        if (SUCCEEDED(result))
        {
            result = builder->AddFontFile(fontFile.Get());
        }
        if (FAILED(result))
        {
            return result;
        }
    }
    // OS のフォントセット API を使い、独自 COM ローダーは持たない。
    ComPtr<IDWriteFontSet> fontSet;
    result = builder->CreateFontSet(fontSet.GetAddressOf());
    if (FAILED(result))
    {
        return result;
    }
    return m_WriteFactory->CreateFontCollectionFromFontSet(
        fontSet.Get(),
        m_FontCollection.GetAddressOf());
}

HRESULT TextRenderer::RecreateRenderTarget(IDXGISurface* surface)
{
    if (!m_DrawFactory || !surface)
    {
        return E_UNEXPECTED;
    }
    ReleaseRenderTarget();
    HRESULT result = S_OK;
    // 96 DPI に固定して SpriteUI のピクセル座標と揃える。画面全体は不透明。
    const D2D1_RENDER_TARGET_PROPERTIES properties = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_IGNORE),
        96.0f,
        96.0f);
    result = m_DrawFactory->CreateDxgiSurfaceRenderTarget(
        surface,
        properties,
        m_RenderTarget.GetAddressOf());
    if (SUCCEEDED(result))
    {
        m_RenderTarget->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
        const D2D1_SIZE_F size = m_RenderTarget->GetSize();
        m_PixelSize = {size.width, size.height};
        result = m_RenderTarget->CreateSolidColorBrush(
            D2D1::ColorF(D2D1::ColorF::White),
            m_Brush.GetAddressOf());
    }
    if (FAILED(result))
    {
        ReleaseRenderTarget();
    }
    return result;
}

void TextRenderer::ReleaseRenderTarget()
{
    // Layout の部分色ブラシも描画先を参照するため、先に提出済み文字を破棄する。
    m_PendingText.clear();
    m_Brush.Reset();
    m_RenderTarget.Reset();
}

HRESULT TextRenderer::CreateLayout(
    const std::wstring& text,
    const Vector2& size,
    ComPtr<IDWriteTextLayout>& layout)
{
    if (!m_WriteFactory || !m_TextFormat)
    {
        return E_UNEXPECTED;
    }
    if (text.size() > (std::numeric_limits<UINT32>::max)() ||
        !MathUtil::IsFinite(size) || size.x <= 0.0f || size.y <= 0.0f)
    {
        return E_INVALIDARG;
    }
    return m_WriteFactory->CreateTextLayout(
        text.c_str(),
        static_cast<UINT32>(text.size()),
        m_TextFormat.Get(),
        size.x,
        size.y,
        layout.GetAddressOf());
}

HRESULT TextRenderer::GetStringWidth(const std::wstring& text, float& outWidth)
{
    ComPtr<IDWriteTextLayout> layout;
    HRESULT result = CreateLayout(text, m_PixelSize, layout);
    if (SUCCEEDED(result))
    {
        result = layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    DWRITE_TEXT_METRICS metrics{};
    if (SUCCEEDED(result))
    {
        result = layout->GetMetrics(&metrics);
    }
    if (SUCCEEDED(result))
    {
        outWidth = metrics.widthIncludingTrailingWhitespace;
    }
    return result;
}

HRESULT TextRenderer::ConvertUtf8(std::string_view text, std::wstring& outText)
{
    if (text.size() > (std::numeric_limits<int>::max)())
    {
        return E_INVALIDARG;
    }
    if (text.empty())
    {
        outText.clear();
        return S_OK;
    }
    const int length = MultiByteToWideChar(
        CP_UTF8,
        MB_ERR_INVALID_CHARS,
        text.data(),
        static_cast<int>(text.size()),
        nullptr,
        0);
    if (!length)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    std::wstring wideText(static_cast<size_t>(length), L'\0');
    if (!MultiByteToWideChar(
        CP_UTF8,
        MB_ERR_INVALID_CHARS,
        text.data(),
        static_cast<int>(text.size()),
        wideText.data(),
        length))
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    outText = std::move(wideText);
    return S_OK;
}

HRESULT TextRenderer::DrawRequest(const TextRequest& request)
{
    const D2D1_POINT_2F position = D2D1::Point2F(request.Position.x, request.Position.y);
    if (request.IsShadow)
    {
        // 部分色を設定する前に影を描き、影まで本文色になることを防ぐ。
        m_Brush->SetColor(request.Style.ShadowColor);
        m_RenderTarget->DrawTextLayout(
            D2D1::Point2F(
            position.x + request.Style.ShadowOffset.x,
            position.y + request.Style.ShadowOffset.y),
            request.Layout.Get(),
            m_Brush.Get(),
            request.Options);
    }
    for (const PartialTextStyle& style : request.PartialStyles)
    {
        if (!style.IsColorUsed)
        {
            continue;
        }
        ComPtr<ID2D1SolidColorBrush> brush;
        HRESULT result = m_RenderTarget->CreateSolidColorBrush(style.Color, brush.GetAddressOf());
        if (SUCCEEDED(result))
        {
            result = request.Layout->SetDrawingEffect(brush.Get(), {style.Start, style.Length});
        }
        if (FAILED(result))
        {
            return result;
        }
    }
    m_Brush->SetColor(request.Style.Color);
    m_RenderTarget->DrawTextLayout(position, request.Layout.Get(), m_Brush.Get(), request.Options);
    return S_OK;
}
