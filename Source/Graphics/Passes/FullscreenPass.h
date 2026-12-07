#pragma once

#include <d3d11.h>
#include <wrl/client.h>

class Renderer;

/// 指定のピクセルシェーダーで全画面三角形を描く。定数バッファと線形 Clamp サンプラーの設定を共通化する。
class FullscreenPass final
{
public:
    // 後処理以外で使う追加設定。既定は「上書き・全画面・深度なし」で、従来の後処理と同じ。
    struct Options
    {
        // output の既存の色へ Alpha で重ねる。
        bool IsAlphaBlended = false;
        // この画素範囲だけで PS を実行する。描画後は元のラスタライザー状態へ戻す。
        const D3D11_RECT* Scissor = nullptr;
        // 読み取り専用の深度と、その深度・stencil の判定。深度画像を SRV として読みながら stencil で画素を選ぶ用。
        ID3D11DepthStencilView* ReadOnlyDepth = nullptr;
        ID3D11DepthStencilState* DepthState = nullptr;
        UINT StencilReference = 0;
    };

    HRESULT Initialize(Renderer& renderer, const char* pixelShaderPath, UINT parameterBytes = 0);
    void Shutdown();
    /// input と output は別のテクスチャ。パラメーターの配置は各パスと HLSL が定義する。
    HRESULT Execute(Renderer& renderer, ID3D11ShaderResourceView* input, ID3D11RenderTargetView* output,
        UINT width, UINT height, const void* parameters = nullptr, ID3D11ShaderResourceView* secondInput = nullptr,
        const Options& options = {});

private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_VertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_PixelShader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_Parameters;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_Sampler;
    // scissor 付きの描画を初めて行うときに作る。
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_ScissorRasterizer;
};
