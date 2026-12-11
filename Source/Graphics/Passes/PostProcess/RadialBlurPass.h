#pragma once

#include "Graphics/Passes/FullscreenPass.h"

/// 表示用の色を画面中央へ向かって引き伸ばす。中央は鮮明なまま、外側ほど強くぼかす。
/// 入出力画像だけを借用し、ゲームの状態は知らない。
class RadialBlurPass final
{
public:
    HRESULT Initialize(Renderer& renderer);
    void Shutdown();
    /// 中心へ寄せる距離の比。0 なら描かない。
    void SetStrength(float strength) { m_Strength = strength; }
    bool IsActive() const { return m_Strength > 0.0f; }
    HRESULT Execute(Renderer& renderer, ID3D11ShaderResourceView* input, ID3D11RenderTargetView* output,
        UINT width, UINT height);

private:
    float m_Strength = 0.0f;
    FullscreenPass m_Pass;
};
