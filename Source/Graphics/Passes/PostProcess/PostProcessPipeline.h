#pragma once

#include "Graphics/Passes/PostProcess/BloomPass.h"
#include "Graphics/Passes/PostProcess/ToneMappingPass.h"
#include "Graphics/Passes/PostProcess/ColorGradingPass.h"
#include "Graphics/Passes/PostProcess/FxaaPass.h"

// Game が所有する描画画像と効果の順序。設定ファイル・ImGui・ゲームオブジェクトは扱わない。
class PostProcessPipeline final
{
public:
    HRESULT Initialize(Renderer& renderer);
    void Shutdown();
    HRESULT BeginScene(Renderer& renderer);
    HRESULT Execute(Renderer& renderer);
    BloomPass& GetBloomPass() { return m_Bloom; }
    const BloomPass& GetBloomPass() const { return m_Bloom; }
    ToneMappingPass& GetToneMappingPass() { return m_ToneMapping; }
    const ToneMappingPass& GetToneMappingPass() const { return m_ToneMapping; }
    ColorGradingPass& GetColorGradingPass() { return m_ColorGrading; }
    const ColorGradingPass& GetColorGradingPass() const { return m_ColorGrading; }
    FxaaPass& GetFxaaPass() { return m_Fxaa; }
    const FxaaPass& GetFxaaPass() const { return m_Fxaa; }

private:
    PostProcessTarget m_Scene;
    PostProcessTarget m_WorkA;
    PostProcessTarget m_WorkB;
    BloomPass m_Bloom;
    ToneMappingPass m_ToneMapping;
    ColorGradingPass m_ColorGrading;
    FxaaPass m_Fxaa;
    FullscreenPass m_OutputTransform;
};
