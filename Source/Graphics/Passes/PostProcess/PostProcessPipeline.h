#pragma once

#include <optional>
#include <SimpleMath.h>

#include "Graphics/Passes/PostProcess/BloomPass.h"
#include "Graphics/Passes/PostProcess/DistanceFogSettings.h"
#include "Graphics/Passes/PostProcess/ToneMappingPass.h"
#include "Graphics/Passes/PostProcess/ColorGradingPass.h"
#include "Graphics/Passes/PostProcess/FxaaPass.h"

// Game が所有する描画画像と効果の順序。設定ファイル・ImGui・ゲームオブジェクトは扱わない。
class Camera;
class Texture;

class PostProcessPipeline final
{
public:
    HRESULT Initialize(Renderer& renderer);
    void Shutdown();
    HRESULT BeginScene(Renderer& renderer,
        const std::optional<DirectX::SimpleMath::Color>& backgroundColor = std::nullopt,
        const Camera* camera = nullptr, const Texture* skybox = nullptr);
    // 不透明物を描いた後、半透明・粒子の前に呼ぶ。深度の距離で描画画像を fogColor へ混ぜる。
    // fog と veil はどちらかだけでもよい（nullptr は使わない）。両方とも無効なら何もしない。
    HRESULT ApplyDistanceFog(Renderer& renderer, const Camera& camera, const DistanceFogSettings* fog, const DustVeilSettings* veil,
        const DirectX::SimpleMath::Color& fogColor);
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
    FullscreenPass m_Skybox;
    FullscreenPass m_DistanceFog;
};
