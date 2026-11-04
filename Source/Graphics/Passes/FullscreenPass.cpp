#include "Graphics/Passes/FullscreenPass.h"

#include <filesystem>
#include <string>

#include <d3dcompiler.h>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ShaderSlots.h"

#include "Resource/ResourceManager.h"

namespace
{
    HRESULT ReadShader(const char* relativePath, Microsoft::WRL::ComPtr<ID3DBlob>& code)
    {
        if (!relativePath) return E_INVALIDARG;

        std::string path, error;
        if (!ResourceManager::ResolvePath(relativePath, path, error)) return E_FAIL;

        const std::filesystem::path shaderPath(std::u8string(path.begin(), path.end()));
        return D3DReadFileToBlob(shaderPath.c_str(), code.GetAddressOf());
    }
}

HRESULT FullscreenPass::Initialize(Renderer& renderer, const char* pixelShaderPath, UINT parameterBytes)
{
    Shutdown();
    ID3D11Device* device = renderer.GetDevice();
    if (!device) return E_UNEXPECTED;

    if (parameterBytes % 16 != 0 || parameterBytes > D3D11_REQ_CONSTANT_BUFFER_ELEMENT_COUNT * 16) return E_INVALIDARG;

    Microsoft::WRL::ComPtr<ID3DBlob> code;
    HRESULT result = ReadShader("shader/FullscreenVS.cso", code);
    if (FAILED(result)) return result;

    result = device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, m_VertexShader.GetAddressOf());
    if (FAILED(result)) return result;

    code.Reset();
    result = ReadShader(pixelShaderPath, code);
    if (FAILED(result)) return result;

    result = device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, m_PixelShader.GetAddressOf());
    if (FAILED(result)) return result;

    if (parameterBytes != 0)
    {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = parameterBytes;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        result = device->CreateBuffer(&desc, nullptr, m_Parameters.GetAddressOf());
        if (FAILED(result)) return result;
    }
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    return device->CreateSamplerState(&sampler, m_Sampler.GetAddressOf());
}

void FullscreenPass::Shutdown()
{
    m_Sampler.Reset();
    m_Parameters.Reset();
    m_PixelShader.Reset();
    m_VertexShader.Reset();
}

HRESULT FullscreenPass::Execute(Renderer& renderer, ID3D11ShaderResourceView* input, ID3D11RenderTargetView* output,
    UINT width, UINT height, const void* parameters, ID3D11ShaderResourceView* secondInput)
{
    ID3D11DeviceContext* context = renderer.GetContext();
    if (!context || !input || !output || width == 0 || height == 0) return E_INVALIDARG;

    if (!m_VertexShader || !m_PixelShader || !m_Sampler) return E_UNEXPECTED;

    if (m_Parameters && !parameters) return E_UNEXPECTED;

    if (m_Parameters)
    {
        context->UpdateSubresource(m_Parameters.Get(), 0, nullptr, parameters, 0, 0);
    }
    // 入力の以前の RTV 結合を外してから SRV として読む。
    context->OMSetRenderTargets(1, &output, nullptr);
    D3D11_VIEWPORT viewport{};
    viewport.Width = static_cast<float>(width);
    viewport.Height = static_cast<float>(height);
    viewport.MaxDepth = 1.0f;
    context->RSSetViewports(1, &viewport);
    renderer.SetDepthMode(Renderer::DepthMode::Disabled);
    renderer.SetBlendMode(Renderer::BlendMode::Opaque);
    renderer.SetCullMode(D3D11_CULL_NONE);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(m_VertexShader.Get(), nullptr, 0);
    context->GSSetShader(nullptr, nullptr, 0);
    context->PSSetShader(m_PixelShader.Get(), nullptr, 0);
    ID3D11Buffer* buffer = m_Parameters.Get();
    context->PSSetConstantBuffers(ShaderSlots::kPostProcess, 1, &buffer);
    ID3D11SamplerState* sampler = m_Sampler.Get();
    context->PSSetSamplers(ShaderSlots::DefaultSampler, 1, &sampler);
    ID3D11ShaderResourceView* inputs[] = {input, secondInput};
    context->PSSetShaderResources(ShaderSlots::kPostProcessInput, 2, inputs);
    context->Draw(3, 0);
    // 次のパスや次フレームで同じテクスチャを描画先にできるよう解除する。
    ID3D11ShaderResourceView* empty[] = {nullptr, nullptr};
    context->PSSetShaderResources(ShaderSlots::kPostProcessInput, 2, empty);
    return S_OK;
}
