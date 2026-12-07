#pragma once

#include "Graphics/Passes/FullscreenPass.h"
#include "Graphics/Passes/PostProcess/PostProcessSettings.h"

/// 入出力画像だけを借用し、ゲーム・編集画面・ファイル操作には依存しない。
class FxaaPass final
{
public:
    HRESULT Initialize(Renderer& renderer);
    void Shutdown();
    HRESULT Execute(Renderer& renderer, ID3D11ShaderResourceView* input, ID3D11RenderTargetView* output,
        UINT width, UINT height);
    const FxaaSettings& GetSettings() const { return m_Settings; }
    void SetSettings(const FxaaSettings& settings) { m_Settings = settings; }

private:
    FxaaSettings m_Settings;
    FullscreenPass m_Pass;
};
