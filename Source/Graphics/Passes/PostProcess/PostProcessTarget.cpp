#include "Graphics/Passes/PostProcess/PostProcessTarget.h"

#include <utility>

// ===== 終了 =====

void PostProcessTarget::Reset()
{
    m_View.Reset();
    m_Target.Reset();
    m_Width = m_Height = 0;
}

// ===== 細部 =====

HRESULT PostProcessTarget::EnsureSize(ID3D11Device* device, UINT width, UINT height)
{
    if (!device || width == 0 || height == 0) return E_INVALIDARG;

    if (m_Target && m_View && m_Width == width && m_Height == height) return S_OK;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    HRESULT result = device->CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
    if (SUCCEEDED(result))
    {
        result = device->CreateRenderTargetView(texture.Get(), nullptr, target.GetAddressOf());
    }
    if (SUCCEEDED(result))
    {
        result = device->CreateShaderResourceView(texture.Get(), nullptr, view.GetAddressOf());
    }
    if (FAILED(result)) return result;

    // 作成成功まで以前の描画先を残す。失敗したサイズでは呼び出し側が描画を中止する。
    m_Target = std::move(target);
    m_View = std::move(view);
    m_Width = width;
    m_Height = height;
    return S_OK;
}
