#pragma once

#include <string>
#include <d3d11.h>
#include <wrl/client.h>

#include "Graphics/Import/TextureSource.h"

/// 色画像の sRGB 変換と、マスクなどの生の値を読む設定を選ぶ。
enum class TextureSamplingMode
{
    ColorSRGB, // 色画像。GPU が RGB をリニア値へ変換する。
    Raw,       // マスクなど。格納値をそのまま使用する。
};

/// 2D テクスチャの読み込みと GPU リソースの所有を担当する。
/// 画素の転送とミップ生成には通常は描画コンテキストを使い、事前読み込み中は専用の遅延コンテキストを使う。
class Texture final
{
public:
    class ScopedUploadContext final
    {
    public:
        explicit ScopedUploadContext(ID3D11DeviceContext* context);
        ~ScopedUploadContext();
        ScopedUploadContext(const ScopedUploadContext&) = delete;
        ScopedUploadContext& operator=(const ScopedUploadContext&) = delete;
    private:
        ID3D11DeviceContext* m_Previous = nullptr;
    };
    Texture() = default;
    ~Texture() = default;
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    Texture(Texture&&) noexcept = default;
    Texture& operator=(Texture&&) noexcept = default;

    /// CPU の画像入力を読み込む。失敗時は error に理由を格納し、以前の GPU リソースを維持する。
    bool Load(
        const TextureSource& source,
        std::string& error,
        TextureSamplingMode samplingMode = TextureSamplingMode::ColorSRGB);
    bool Load(const std::string& filename, TextureSamplingMode samplingMode = TextureSamplingMode::ColorSRGB);
    /// PNG、JPEG、DDS などの画像ファイル全体を受け取る。RGBA の画素配列ではない。
    bool LoadFromMemory(
        const unsigned char* data,
        int length,
        TextureSamplingMode samplingMode = TextureSamplingMode::ColorSRGB);
    bool CreateSolidColor(
        unsigned char r,
        unsigned char g,
        unsigned char b,
        unsigned char a,
        TextureSamplingMode samplingMode = TextureSamplingMode::ColorSRGB);
    bool CreateWhite(TextureSamplingMode samplingMode = TextureSamplingMode::ColorSRGB);
    bool CreateCheckerboard(int textureSize = 128, TextureSamplingMode samplingMode = TextureSamplingMode::ColorSRGB);

    void SetGpu(UINT slot = 0) const;
    bool IsLoaded() const { return m_ShaderResourceView != nullptr; }
    ID3D11ShaderResourceView* GetShaderResourceView() const { return m_ShaderResourceView.Get(); }
    int GetWidth() const { return m_Width; }
    int GetHeight() const { return m_Height; }
    DXGI_FORMAT GetFormat() const { return m_Format; }

private:
    static thread_local ID3D11DeviceContext* s_UploadContext;
    bool LoadDDS(const std::string& filename, TextureSamplingMode samplingMode);
    bool LoadDDSFromMemory(const unsigned char* data, size_t length, TextureSamplingMode samplingMode);
    bool ApplyDDSResource(ID3D11Resource* resource, ID3D11ShaderResourceView* view);
    bool CreateTextureResource(const unsigned char* pixels, int width, int height, TextureSamplingMode samplingMode);

    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_ShaderResourceView;
    int m_Width = 0;
    int m_Height = 0;
    DXGI_FORMAT m_Format = DXGI_FORMAT_UNKNOWN;
};
