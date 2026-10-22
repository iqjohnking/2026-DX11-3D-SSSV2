#include "ToneMappingPass.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <d3dcompiler.h>
#include "ColorSpace.h"
#include "Renderer.h"
#include "ResourceManager.h"
#include "ShaderSlots.h"

using Microsoft::WRL::ComPtr;

namespace
{
    // V1 の ToneMappingBuffer と同じ 16 バイト。
    struct ToneMappingBufferData
    {
        float Exposure = 1.0f;
        float Enabled = 0.0f;
        float Padding[2]{};
    };
    static_assert(sizeof(ToneMappingBufferData) == 16);

    // V1 と同じ範囲。ゼロや非有限値で画面を黒くしない。
    constexpr float kMinExposure = 0.01f;
    constexpr float kMaxExposure = 16.0f;

    HRESULT ReadShader(const char* relativePath, ComPtr<ID3DBlob>& code)
    {
        std::string path, error;
        if (!ResourceManager::ResolvePath(relativePath, path, error)) return E_FAIL;
        const std::filesystem::path shaderPath(std::u8string(path.begin(), path.end()));
        return D3DReadFileToBlob(shaderPath.c_str(), code.GetAddressOf());
    }
}

HRESULT ToneMappingPass::Initialize(Renderer& renderer)
{
    Shutdown();
    ID3D11Device* device = renderer.GetDevice();
    if (!device) return E_UNEXPECTED;
    ComPtr<ID3DBlob> code;
    HRESULT result = ReadShader("shader/FullscreenVS.cso", code);
    if (FAILED(result)) return result;
    result = device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
        m_FullscreenShader.GetAddressOf());
    if (FAILED(result)) return result;
    code.Reset();
    result = ReadShader("shader/ToneMappingPS.cso", code);
    if (FAILED(result)) return result;
    result = device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
        m_ToneMappingShader.GetAddressOf());
    if (FAILED(result)) return result;
    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof(ToneMappingBufferData);
    buffer.Usage = D3D11_USAGE_DEFAULT;
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    result = device->CreateBuffer(&buffer, nullptr, m_ParameterBuffer.GetAddressOf());
    if (FAILED(result)) return result;
    return EnsureTarget(device, renderer.GetWidth(), renderer.GetHeight());
}

void ToneMappingPass::Shutdown()
{
    m_Settings = ToneMappingSettings{};
    m_Width = 0;
    m_Height = 0;
    m_View.Reset();
    m_Target.Reset();
    m_Texture.Reset();
    m_ParameterBuffer.Reset();
    m_ToneMappingShader.Reset();
    m_FullscreenShader.Reset();
}

ToneMappingSettings ToneMappingPass::SanitizeSettings(ToneMappingSettings settings)
{
    settings.Exposure = std::isfinite(settings.Exposure)
        ? std::clamp(settings.Exposure, kMinExposure, kMaxExposure) : ToneMappingSettings{}.Exposure;
    return settings;
}

HRESULT ToneMappingPass::EnsureTarget(ID3D11Device* device, UINT width, UINT height)
{
    if (m_Target && width == m_Width && height == m_Height) return S_OK;
    if (width == 0 || height == 0) return E_INVALIDARG;
    // V1 と同じ浮動小数点の描画先。作成に失敗した場合は前の資源を残さない。
    m_View.Reset();
    m_Target.Reset();
    m_Texture.Reset();
    m_Width = 0;
    m_Height = 0;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    HRESULT result = device->CreateTexture2D(&desc, nullptr, m_Texture.GetAddressOf());
    if (SUCCEEDED(result)) result = device->CreateRenderTargetView(m_Texture.Get(), nullptr, m_Target.GetAddressOf());
    if (SUCCEEDED(result)) result = device->CreateShaderResourceView(m_Texture.Get(), nullptr, m_View.GetAddressOf());
    if (FAILED(result))
    {
        m_View.Reset();
        m_Target.Reset();
        m_Texture.Reset();
        return result;
    }
    m_Width = width;
    m_Height = height;
    return S_OK;
}

HRESULT ToneMappingPass::BeginScene(Renderer& renderer)
{
    ID3D11Device* device = renderer.GetDevice();
    ID3D11DeviceContext* context = renderer.GetContext();
    if (!device || !context || !renderer.GetDepthTarget()) return E_UNEXPECTED;
    const HRESULT result = EnsureTarget(device, renderer.GetWidth(), renderer.GetHeight());
    if (FAILED(result)) return result;
    ID3D11RenderTargetView* target = m_Target.Get();
    context->OMSetRenderTargets(1, &target, renderer.GetDepthTarget());
    // 画面の背景色は表示用の sRGB 値なので、HDR ではリニア値で消去する。
    const DirectX::SimpleMath::Color background = ColorSpace::SrgbToLinear(DirectX::SimpleMath::Color(
        Renderer::kBackgroundColor[0], Renderer::kBackgroundColor[1],
        Renderer::kBackgroundColor[2], Renderer::kBackgroundColor[3]));
    const float clearColor[] = {background.x, background.y, background.z, background.w};
    context->ClearRenderTargetView(target, clearColor);
    return S_OK;
}

void ToneMappingPass::Execute(Renderer& renderer)
{
    ID3D11DeviceContext* context = renderer.GetContext();
    ID3D11RenderTargetView* output = renderer.GetBackBufferTarget();
    if (!context || !output || !m_View || !m_FullscreenShader || !m_ToneMappingShader || !m_ParameterBuffer) return;

    ToneMappingBufferData data;
    data.Exposure = m_Settings.Exposure;
    data.Enabled = (m_Settings.Enabled) ? 1.0f : 0.0f;
    context->UpdateSubresource(m_ParameterBuffer.Get(), 0, nullptr, &data, 0, 0);

    // 入力に使う HDR を描画先から外してから読む。
    context->OMSetRenderTargets(1, &output, nullptr);
    renderer.SetDepthMode(Renderer::DepthMode::Disabled);
    renderer.SetBlendMode(Renderer::BlendMode::Opaque);
    renderer.SetCullMode(D3D11_CULL_NONE);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(m_FullscreenShader.Get(), nullptr, 0);
    context->GSSetShader(nullptr, nullptr, 0);
    context->PSSetShader(m_ToneMappingShader.Get(), nullptr, 0);
    ID3D11Buffer* buffer = m_ParameterBuffer.Get();
    context->PSSetConstantBuffers(ShaderSlots::kToneMapping, 1, &buffer);
    ID3D11ShaderResourceView* view = m_View.Get();
    context->PSSetShaderResources(ShaderSlots::kToneMappingInput, 1, &view);
    context->Draw(3, 0);

    // 次のフレームで HDR を描画先に戻せるよう、読み取り用の結合を外す。
    ID3D11ShaderResourceView* emptyView = nullptr;
    context->PSSetShaderResources(ShaderSlots::kToneMappingInput, 1, &emptyView);
    renderer.BindBackBuffer();
}
