#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <memory>
#include <string>

// DX11 の装置、交換チェーン、描画先を管理する。
class Renderer final
{
public:
    static std::shared_ptr<Renderer> GetInstance();
    ~Renderer() = default;
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    HRESULT Initialize(HWND window, UINT width, UINT height);
    HRESULT Resize(UINT width, UINT height);
    HRESULT Draw();
    HRESULT Present();
    void Shutdown();

    ID3D11Device* GetDevice() const { return m_Device.Get(); }
    ID3D11DeviceContext* GetContext() const { return m_Context.Get(); }
    UINT GetWidth() const { return m_Width; }
    UINT GetHeight() const { return m_Height; }
    const std::string& GetAdapterName() const { return m_AdapterName; }

private:
    Renderer() = default;
    HRESULT CreateRenderTarget();

    Microsoft::WRL::ComPtr<ID3D11Device> m_Device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_Context;
    Microsoft::WRL::ComPtr<IDXGISwapChain> m_SwapChain;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_RenderTarget;
    std::string m_AdapterName;
    UINT m_Width = 0;
    UINT m_Height = 0;
};
