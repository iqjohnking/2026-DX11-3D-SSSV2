#pragma once

#include "Graphics/Passes/FullscreenPass.h"
#include "Graphics/Passes/PostProcess/PostProcessTarget.h"
#include "Graphics/Passes/PostProcess/PostProcessSettings.h"

/// HDR 全体の明部を抽出し、半解像度でぼかして元の画像に加算する。
class BloomPass final
{
public:
    HRESULT Initialize(Renderer& renderer);
    void Shutdown();
    HRESULT Execute(Renderer& renderer, ID3D11ShaderResourceView* input, ID3D11RenderTargetView* output,
        UINT width, UINT height);
    const BloomSettings& GetSettings() const { return m_Settings; }
    void SetSettings(const BloomSettings& settings) { m_Settings = SanitizeSettings(settings); }
    static BloomSettings SanitizeSettings(BloomSettings settings);

private:
    BloomSettings m_Settings;
    PostProcessTarget m_BlurA;
    PostProcessTarget m_BlurB;
    FullscreenPass m_Extract;
    FullscreenPass m_Blur;
    FullscreenPass m_Composite;
};
