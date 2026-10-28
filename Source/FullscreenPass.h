#pragma once

#include <d3d11.h>
#include <wrl/client.h>

class Renderer;

// 全画面三角形、定数バッファ、線形 Clamp サンプラーだけを共用する。効果の判断はしない。
class FullscreenPass final
{
public:
    HRESULT Initialize(Renderer& renderer, const char* pixelShaderPath, UINT parameterBytes = 0);
    void Shutdown();
    // input と output は別のテクスチャ。パラメーターの配置は各パスと HLSL が定義する。
    HRESULT Execute(Renderer& renderer, ID3D11ShaderResourceView* input, ID3D11RenderTargetView* output,
        UINT width, UINT height, const void* parameters = nullptr, ID3D11ShaderResourceView* secondInput = nullptr);

private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_VertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_PixelShader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_Parameters;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_Sampler;
};
