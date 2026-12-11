#pragma once

#include <SimpleMath.h>
#include "Graphics/Passes/FullscreenPass.h"

/// このフレームの波紋の量。Strength が 0 なら描かない。
struct RippleParameters
{
    // 中心（画面の比）、半径と帯の幅（画面の高さに対する比）、押し広げる量。
    DirectX::SimpleMath::Vector2 Center{0.5f, 0.5f};
    float Radius = 0.0f;
    float Width = 0.0f;
    float Strength = 0.0f;
};

/// 表示用の色に、一点から広がる波紋の歪みと淡い光を掛ける。入出力画像だけを借用し、ゲームの状態は知らない。
class RipplePass final
{
public:
    HRESULT Initialize(Renderer& renderer);
    void Shutdown();
    void SetParameters(const RippleParameters& parameters) { m_Parameters = parameters; }
    bool IsActive() const { return m_Parameters.Strength > 0.0f; }
    HRESULT Execute(Renderer& renderer, ID3D11ShaderResourceView* input, ID3D11RenderTargetView* output,
        UINT width, UINT height);

private:
    RippleParameters m_Parameters;
    FullscreenPass m_Pass;
};
