#pragma once

#include "Graphics/Passes/FullscreenPass.h"
#include "Graphics/Passes/PostProcess/ToneMappingSettings.h"

/// HDR をリニア SDR へ変換する。描画先の所有、表示色への変換、UI は扱わない。
class ToneMappingPass final
{
public:
    HRESULT Initialize(Renderer& renderer);
    void Shutdown();
    HRESULT Execute(Renderer& renderer, ID3D11ShaderResourceView* input, ID3D11RenderTargetView* output,
        UINT width, UINT height);
    const ToneMappingSettings& GetSettings() const { return m_Settings; }
    void SetSettings(const ToneMappingSettings& settings) { m_Settings = SanitizeSettings(settings); }
    static ToneMappingSettings SanitizeSettings(ToneMappingSettings settings);

private:
    ToneMappingSettings m_Settings;
    FullscreenPass m_Pass;
};
