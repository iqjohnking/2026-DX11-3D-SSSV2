#include "Graphics/Material/Texture.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <limits>
#include <vector>

#include <DirectXTex/DDSTextureLoader11.h>
#include <stb/stb_image.h>

#include "Graphics/Device/Renderer.h"

using Microsoft::WRL::ComPtr;

thread_local ID3D11DeviceContext* Texture::s_UploadContext = nullptr;

// ===== 準備 =====

Texture::ScopedUploadContext::ScopedUploadContext(ID3D11DeviceContext* context) : m_Previous(s_UploadContext)
{
    s_UploadContext = context;
}

Texture::ScopedUploadContext::~ScopedUploadContext()
{
    s_UploadContext = m_Previous;
}

bool Texture::Load(const TextureSource& source, std::string& error, TextureSamplingMode samplingMode)
{
    error.clear();
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer || renderer->GetDevice() == nullptr || renderer->GetContext() == nullptr)
    {
        error = "Renderer must be initialized before loading texture: " + source.Name;
        return false;
    }
    bool isLoaded = false;
    switch (source.Type)
    {
    case TextureSource::Kind::ExternalFile:
        try
        {
            isLoaded = Load(source.FilePath, samplingMode);
        }
        catch (const std::filesystem::filesystem_error& exception)
        {
            error = "Invalid texture path: " + source.FilePath + " — " + exception.what();
            return false;
        }
        break;
    case TextureSource::Kind::EncodedImage:
        if (source.Bytes.size() > static_cast<size_t>((std::numeric_limits<int>::max)()))
        {
            error = "Encoded texture exceeds the decoder size limit: " + source.Name;
            return false;
        }
        isLoaded = LoadFromMemory(source.Bytes.data(), static_cast<int>(source.Bytes.size()), samplingMode);
        break;
    case TextureSource::Kind::RgbaPixels:
        if (source.Width == 0 || source.Height == 0 ||
            source.Width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
            source.Height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
            source.Bytes.size() != static_cast<size_t>(source.Width) * source.Height * 4)
        {
            error = "RGBA texture dimensions or pixel size are invalid: " + source.Name;
            return false;
        }
        isLoaded = CreateTextureResource(
            source.Bytes.data(),
            static_cast<int>(source.Width),
            static_cast<int>(source.Height),
            samplingMode);
        break;
    }
    if (!isLoaded)
    {
        error = "Failed to decode image or create GPU texture: " + source.Name;
    }
    return isLoaded;
}

bool Texture::Load(const std::string& filename, TextureSamplingMode samplingMode)
{
    std::string extension = std::filesystem::path(std::u8string(filename.begin(), filename.end())).extension().string();
    std::transform(
        extension.begin(),
        extension.end(),
        extension.begin(),
        [](unsigned char value) { return static_cast<char>(std::tolower(value)); });
    if (extension == ".dds")
    {
        return LoadDDS(filename, samplingMode);
    }

    int width = 0, height = 0, channels = 0;
    unsigned char* pixels = stbi_load(filename.c_str(), &width, &height, &channels, STBI_rgb_alpha);
    if (pixels == nullptr)
    {
        return false;
    }
    const bool isCreated = CreateTextureResource(pixels, width, height, samplingMode);
    stbi_image_free(pixels);
    return isCreated;
}

bool Texture::LoadFromMemory(const unsigned char* data, int length, TextureSamplingMode samplingMode)
{
    if (data == nullptr || length <= 0)
    {
        return false;
    }
    // 内蔵 DDS もファイル入力と同じ形式・ミップ保持の経路を使う。
    if (length >= 4 && std::memcmp(data, "DDS ", 4) == 0)
    {
        return LoadDDSFromMemory(data, static_cast<size_t>(length), samplingMode);
    }
    int width = 0, height = 0, channels = 0;
    unsigned char* pixels = stbi_load_from_memory(data, length, &width, &height, &channels, STBI_rgb_alpha);
    if (pixels == nullptr)
    {
        return false;
    }
    const bool isCreated = CreateTextureResource(pixels, width, height, samplingMode);
    stbi_image_free(pixels);
    return isCreated;
}

bool Texture::CreateWhite(TextureSamplingMode samplingMode)
{
    return CreateSolidColor(255, 255, 255, 255, samplingMode);
}

bool Texture::CreateSolidColor(
    unsigned char r,
    unsigned char g,
    unsigned char b,
    unsigned char a,
    TextureSamplingMode samplingMode)
{
    const unsigned char pixels[4] = {r, g, b, a};
    return CreateTextureResource(pixels, 1, 1, samplingMode);
}

bool Texture::CreateCheckerboard(int textureSize, TextureSamplingMode samplingMode)
{
    if (textureSize < 2 || textureSize > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)
    {
        return false;
    }
    std::vector<unsigned char> pixels(static_cast<size_t>(textureSize) * textureSize * 4);
    const int halfSize = textureSize / 2;
    for (int y = 0; y < textureSize; ++y)
    {
        for (int x = 0; x < textureSize; ++x)
        {
            const unsigned char value = ((x >= halfSize) != (y >= halfSize)) ? 190 : 105;
            const size_t index = (static_cast<size_t>(y) * textureSize + x) * 4;
            pixels[index] = value;
            pixels[index + 1] = value;
            pixels[index + 2] = value;
            pixels[index + 3] = 255;
        }
    }
    return CreateTextureResource(pixels.data(), textureSize, textureSize, samplingMode);
}

void Texture::SetGpu(UINT slot) const
{
    ID3D11DeviceContext* context = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        context = renderer->GetContext();
    }
    if (context == nullptr)
    {
        return;
    }
    // 未読み込みの場合は nullptr を渡し、前のテクスチャのバインドを解除する。
    ID3D11ShaderResourceView* view = m_ShaderResourceView.Get();
    context->PSSetShaderResources(slot, 1, &view);
}

// ===== 細部 =====

bool Texture::CreateTextureResource(
    const unsigned char* pixels,
    int width,
    int height,
    TextureSamplingMode samplingMode)
{
    if (pixels == nullptr || width <= 0 || height <= 0 ||
        width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)
    {
        return false;
    }

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return false;

    ID3D11Device* device = renderer->GetDevice();
    ID3D11DeviceContext* context = s_UploadContext ? s_UploadContext : renderer->GetContext();
    if (device == nullptr || context == nullptr)
    {
        return false;
    }

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = 0;
    desc.ArraySize = 1;
    desc.Format = (samplingMode == TextureSamplingMode::ColorSRGB)
                      ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;

    ComPtr<ID3D11Texture2D> texture;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, texture.GetAddressOf())))
    {
        return false;
    }
    context->UpdateSubresource(texture.Get(), 0, nullptr, pixels, static_cast<UINT>(width * 4), 0);

    ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, view.GetAddressOf())))
    {
        return false;
    }
    context->GenerateMips(view.Get());

    // 作成に成功してから置き換え、失敗時は以前の画像とサイズを維持する。
    m_ShaderResourceView = std::move(view);
    m_Width = width;
    m_Height = height;
    m_Format = desc.Format;
    return true;
}

bool Texture::LoadDDS(const std::string& filename, TextureSamplingMode samplingMode)
{
    ID3D11Device* device = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        device = renderer->GetDevice();
    }
    if (device == nullptr)
    {
        return false;
    }

    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11ShaderResourceView> view;
    const std::wstring path = std::filesystem::path(std::u8string(filename.begin(), filename.end())).wstring();
    // DDS に保存された圧縮形式とミップを維持する。
    const DirectX::DDS_LOADER_FLAGS flags = (samplingMode == TextureSamplingMode::ColorSRGB)
                           ? DirectX::DDS_LOADER_FORCE_SRGB : DirectX::DDS_LOADER_DEFAULT;
    const HRESULT hr = DirectX::CreateDDSTextureFromFileEx(
        device,
        path.c_str(),
        0,
        D3D11_USAGE_DEFAULT,
        D3D11_BIND_SHADER_RESOURCE,
        0,
        0,
        flags,
        resource.GetAddressOf(),
        view.GetAddressOf());
    return SUCCEEDED(hr) && ApplyDDSResource(resource.Get(), view.Get());
}

bool Texture::LoadDDSFromMemory(const unsigned char* data, size_t length, TextureSamplingMode samplingMode)
{
    ID3D11Device* device = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        device = renderer->GetDevice();
    }
    if (device == nullptr)
    {
        return false;
    }
    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11ShaderResourceView> view;
    const DirectX::DDS_LOADER_FLAGS flags = (samplingMode == TextureSamplingMode::ColorSRGB)
                           ? DirectX::DDS_LOADER_FORCE_SRGB : DirectX::DDS_LOADER_DEFAULT;
    const HRESULT hr = DirectX::CreateDDSTextureFromMemoryEx(
        device,
        data,
        length,
        0,
        D3D11_USAGE_DEFAULT,
        D3D11_BIND_SHADER_RESOURCE,
        0,
        0,
        flags,
        resource.GetAddressOf(),
        view.GetAddressOf());
    return SUCCEEDED(hr) && ApplyDDSResource(resource.Get(), view.Get());
}

bool Texture::ApplyDDSResource(ID3D11Resource* resource, ID3D11ShaderResourceView* view)
{
    if (resource == nullptr || view == nullptr)
    {
        return false;
    }
    ComPtr<ID3D11Texture2D> texture;
    if (FAILED(resource->QueryInterface(IID_PPV_ARGS(texture.GetAddressOf()))))
    {
        return false;
    }
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc{};
    view->GetDesc(&viewDesc);
    // キューブマップ一枚は、六面を持つ 2D テクスチャ配列として作られる。
    const bool isSingleCube = (desc.MiscFlags & D3D11_RESOURCE_MISC_TEXTURECUBE) != 0 &&
        desc.ArraySize == 6 && viewDesc.ViewDimension == D3D11_SRV_DIMENSION_TEXTURECUBE;
    if ((desc.ArraySize != 1 && !isSingleCube) || desc.SampleDesc.Count != 1)
    {
        return false;
    }
    m_Width = static_cast<int>(desc.Width);
    m_Height = static_cast<int>(desc.Height);
    m_Format = desc.Format;
    m_ShaderResourceView = view;
    return true;
}
