#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <memory>
#include <string>
#include <array>
#include <SimpleMath.h>

class Camera;
class TextRenderer;

// DX11 の装置、交換チェーン、描画先を管理する。
class Renderer final
{
public:
    enum class DepthMode { ReadWrite, ReadOnly, Disabled };
    enum class BlendMode { Opaque, Alpha, Additive };
    enum class TextureAddressMode { Wrap, Clamp };
    static std::shared_ptr<Renderer> GetInstance();
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    HRESULT Initialize(HWND window, UINT width, UINT height);
    HRESULT Resize(UINT width, UINT height);
    HRESULT BeginFrame();
    // 場面の UI 提出後、ImGui の前に文字を描画する。
    HRESULT DrawText();
    HRESULT Present();
    void Shutdown();
    void SetCamera(const Camera& camera);
    void SetProjection2D();
    const DirectX::SimpleMath::Vector3& GetCameraPosition() const { return m_CameraPosition; }
    const DirectX::SimpleMath::Matrix& GetViewMatrix() const { return m_Matrices.View; }
    void SetWorldMatrix(const DirectX::SimpleMath::Matrix& world);
    void SetDepthMode(DepthMode mode);
    void SetBlendMode(BlendMode mode);
    void SetCullMode(D3D11_CULL_MODE mode);
    void SetTextureAddressMode(TextureAddressMode mode);

    // フォント設定・文字提出は TextRenderer 側へ委譲する。
    TextRenderer* GetTextRenderer() const { return m_TextRenderer.get(); }

    ID3D11Device* GetDevice() const { return m_Device.Get(); }
    ID3D11DeviceContext* GetContext() const { return m_Context.Get(); }
    UINT GetWidth() const { return m_Width; }
    UINT GetHeight() const { return m_Height; }
    const std::string& GetAdapterName() const { return m_AdapterName; }

private:
    Renderer();
    HRESULT CreateRenderTarget();
    HRESULT Create3DResources();
    struct MatrixBufferData
    {
        // HLSL は row_major。CPU と同じ行列配置なので転置しない。
        DirectX::SimpleMath::Matrix World = DirectX::SimpleMath::Matrix::Identity;
        DirectX::SimpleMath::Matrix View = DirectX::SimpleMath::Matrix::Identity;
        DirectX::SimpleMath::Matrix Projection = DirectX::SimpleMath::Matrix::Identity;
    };

    std::unique_ptr<TextRenderer> m_TextRenderer;
    Microsoft::WRL::ComPtr<ID3D11Device> m_Device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_Context;
    Microsoft::WRL::ComPtr<IDXGISwapChain> m_SwapChain;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_RenderTarget;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_DepthTarget;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_MatrixBuffer;
    std::array<Microsoft::WRL::ComPtr<ID3D11DepthStencilState>, 3> m_DepthStates;
    std::array<Microsoft::WRL::ComPtr<ID3D11BlendState>, 3> m_BlendStates;
    std::array<Microsoft::WRL::ComPtr<ID3D11RasterizerState>, 3> m_CullStates;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_Sampler;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_ClampSampler;
    DirectX::SimpleMath::Vector3 m_CameraPosition{};
    MatrixBufferData m_Matrices;
    std::string m_AdapterName;
    UINT m_Width = 0;
    UINT m_Height = 0;
};
