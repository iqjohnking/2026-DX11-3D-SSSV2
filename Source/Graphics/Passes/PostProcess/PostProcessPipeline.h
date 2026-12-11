#pragma once

#include <optional>
#include <SimpleMath.h>

#include "Graphics/Passes/PostProcess/BloomPass.h"
#include "Graphics/Passes/PostProcess/DistanceFogSettings.h"
#include "Graphics/Passes/PostProcess/ToneMappingPass.h"
#include "Graphics/Passes/PostProcess/ColorGradingPass.h"
#include "Graphics/Passes/PostProcess/FxaaPass.h"
#include "Graphics/Passes/PostProcess/RadialBlurPass.h"
#include "Graphics/Passes/PostProcess/RipplePass.h"
#include "Graphics/Passes/PostProcess/ScreenGlitchPass.h"

// Game が所有する描画画像と効果の順序。設定ファイル・ImGui・ゲームオブジェクトは扱わない。
class Camera;
class Texture;

/// HDR の描画先と後処理用の一時画像を持ち、霧から最終出力までの順序を決める。
class PostProcessPipeline final
{
public:
    HRESULT Initialize(Renderer& renderer);
    void Shutdown();
    HRESULT BeginScene(Renderer& renderer,
        const std::optional<DirectX::SimpleMath::Color>& backgroundColor = std::nullopt,
        const Camera* camera = nullptr, const Texture* skybox = nullptr);
    /// 不透明物を描いた後、半透明・粒子の前に呼ぶ。深度の距離で描画画像を fogColor へ混ぜる。
    /// fog と veil は個別に nullptr で無効にできる。両方が無効なら描画しない。
    HRESULT ApplyDistanceFog(Renderer& renderer, const Camera& camera, const DistanceFogSettings* fog, const DustVeilSettings* veil,
        const DirectX::SimpleMath::Color& fogColor);
    /// 現在の HDR 色を後処理用の一時画像にコピーし、半透明描画中だけ参照させる。
    ID3D11ShaderResourceView* CaptureSceneColor(Renderer& renderer);
    /// Bloom、トーンマッピング、色補正、表示用変換を適用し、設定に応じて FXAA を通す。放射ぼかしと乱れの量があれば最後に掛ける。
    HRESULT Execute(Renderer& renderer);
    BloomPass& GetBloomPass() { return m_Bloom; }
    const BloomPass& GetBloomPass() const { return m_Bloom; }
    ToneMappingPass& GetToneMappingPass() { return m_ToneMapping; }
    const ToneMappingPass& GetToneMappingPass() const { return m_ToneMapping; }
    ColorGradingPass& GetColorGradingPass() { return m_ColorGrading; }
    const ColorGradingPass& GetColorGradingPass() const { return m_ColorGrading; }
    FxaaPass& GetFxaaPass() { return m_Fxaa; }
    const FxaaPass& GetFxaaPass() const { return m_Fxaa; }
    RipplePass& GetRipplePass() { return m_Ripple; }
    RadialBlurPass& GetRadialBlurPass() { return m_RadialBlur; }
    ScreenGlitchPass& GetScreenGlitchPass() { return m_ScreenGlitch; }

private:
    PostProcessTarget m_Scene;
    PostProcessTarget m_WorkA;
    PostProcessTarget m_WorkB;
    BloomPass m_Bloom;
    ToneMappingPass m_ToneMapping;
    ColorGradingPass m_ColorGrading;
    FxaaPass m_Fxaa;
    RipplePass m_Ripple;
    RadialBlurPass m_RadialBlur;
    ScreenGlitchPass m_ScreenGlitch;
    FullscreenPass m_OutputTransform;
    FullscreenPass m_Skybox;
    FullscreenPass m_DistanceFog;
};
