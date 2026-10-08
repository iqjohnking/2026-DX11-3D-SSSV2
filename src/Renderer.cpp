#include "Renderer.h"

#include <dxgi1_6.h>

std::shared_ptr<Renderer> Renderer::GetInstance()
{
    static std::shared_ptr<Renderer> instance(new Renderer());
    return instance;
}

HRESULT Renderer::Initialize(HWND window, UINT width, UINT height)
{
    if (m_SwapChain)
        return S_OK;
    m_Width = width;
    m_Height = height;

    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    HRESULT result = CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()));
    if (FAILED(result))
        return result;
    Microsoft::WRL::ComPtr<IDXGIFactory6> preferredFactory;
    factory.As(&preferredFactory);

    // 高性能順で列挙し、DX11 に対応するハードウェアを選ぶ。
    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    constexpr D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0 };
    for (UINT index = 0; ; ++index)
    {
        adapter.Reset();
        result = preferredFactory
            ? preferredFactory->EnumAdapterByGpuPreference(index, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                IID_PPV_ARGS(adapter.GetAddressOf()))
            : factory->EnumAdapters1(index, adapter.GetAddressOf());
        if (result == DXGI_ERROR_NOT_FOUND)
            return DXGI_ERROR_UNSUPPORTED;
        if (FAILED(result))
            return result;
        DXGI_ADAPTER_DESC1 adapterDescription{};
        if (FAILED(adapter->GetDesc1(&adapterDescription)) || (adapterDescription.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
            continue;
        if (SUCCEEDED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 1, D3D11_SDK_VERSION,
            m_Device.GetAddressOf(), nullptr, m_Context.GetAddressOf())))
        {
            const int length = WideCharToMultiByte(CP_UTF8, 0, adapterDescription.Description, -1, nullptr, 0, nullptr, nullptr);
            if (length > 0)
            {
                m_AdapterName.resize(static_cast<size_t>(length));
                WideCharToMultiByte(CP_UTF8, 0, adapterDescription.Description, -1,
                    m_AdapterName.data(), length, nullptr, nullptr);
                m_AdapterName.pop_back();
            }
            break;
        }
        m_Device.Reset();
        m_Context.Reset();
    }

    DXGI_SWAP_CHAIN_DESC description{};
    description.BufferDesc.Width = width;
    description.BufferDesc.Height = height;
    description.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    description.SampleDesc.Count = 1;
    description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    description.BufferCount = 2;
    description.OutputWindow = window;
    description.Windowed = TRUE;
    description.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    result = factory->CreateSwapChain(m_Device.Get(), &description, m_SwapChain.GetAddressOf());
    if (FAILED(result))
        return result;
    // 独占全画面への Alt+Enter 切り替えは使用しない。
    result = factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
    return FAILED(result) ? result : CreateRenderTarget();
}

HRESULT Renderer::CreateRenderTarget()
{
    Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuffer;
    HRESULT result = m_SwapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()));
    if (FAILED(result))
        return result;
    return m_Device->CreateRenderTargetView(backBuffer.Get(), nullptr, m_RenderTarget.GetAddressOf());
}

HRESULT Renderer::Resize(UINT width, UINT height)
{
    if (!m_SwapChain || width == 0 || height == 0)
        return S_OK;
    if (width == m_Width && height == m_Height)
        return S_OK;
    m_Context->OMSetRenderTargets(0, nullptr, nullptr);
    m_RenderTarget.Reset();
    const HRESULT result = m_SwapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(result))
        return result;
    m_Width = width;
    m_Height = height;
    return CreateRenderTarget();
}

HRESULT Renderer::Draw()
{
    if (!m_RenderTarget)
        return E_UNEXPECTED;
    ID3D11RenderTargetView* target = m_RenderTarget.Get();
    m_Context->OMSetRenderTargets(1, &target, nullptr);
    D3D11_VIEWPORT viewport{};
    viewport.Width = static_cast<float>(m_Width);
    viewport.Height = static_cast<float>(m_Height);
    viewport.MaxDepth = 1.0f;
    m_Context->RSSetViewports(1, &viewport);
    constexpr float background[] = { 0.08f, 0.10f, 0.14f, 1.0f };
    m_Context->ClearRenderTargetView(target, background);
    return S_OK;
}

HRESULT Renderer::Present()
{
    return m_SwapChain ? m_SwapChain->Present(1, 0) : E_UNEXPECTED;
}

void Renderer::Shutdown()
{
    if (m_Context)
    {
        m_Context->ClearState();
        m_Context->Flush();
    }
    m_RenderTarget.Reset();
    m_SwapChain.Reset();
    m_Context.Reset();
    m_Device.Reset();
    m_AdapterName.clear();
    m_Width = 0;
    m_Height = 0;
}
