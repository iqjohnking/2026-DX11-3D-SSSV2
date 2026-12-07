#pragma once

#include "Graphics/Passes/FullscreenPass.h"
#include "Graphics/Passes/PostProcess/PostProcessSettings.h"

/// 入出力画像だけを借用し、ゲーム・編集画面・ファイル操作には依存しない。
class ColorGradingPass final
{
public:
    HRESULT Initialize(Renderer& renderer);
    void Shutdown();
    HRESULT Execute(Renderer& renderer, ID3D11ShaderResourceView* input, ID3D11RenderTargetView* output,
        UINT width, UINT height);
    const ColorGradingSettings& GetSettings() const { return m_Settings; }
    void SetSettings(const ColorGradingSettings& settings) { m_Settings = SanitizeSettings(settings); }
    static ColorGradingSettings SanitizeSettings(ColorGradingSettings settings);

private:
    ColorGradingSettings m_Settings;
    FullscreenPass m_Pass;
};
