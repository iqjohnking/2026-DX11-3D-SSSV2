#pragma once

#include "Graphics/Passes/FullscreenPass.h"

/// このフレームの画面の乱れの量。量はすべて画面に対する比。全て 0 なら描かない。
struct ScreenGlitchParameters
{
    // TearLine（上からの比）より上を、横と縦へずらす。下は逆向きに半分だけずらす。
    float TearOffsetX = 0.0f;
    float TearOffsetY = 0.0f;
    float TearLine = 0.5f;
    // 細い横帯を、乱数で選んで横へずらす強さ（0～1）。
    float BandStrength = 0.0f;
    // 赤と青を左右へ分ける量。
    float RgbSplit = 0.0f;
    // 横へずらした写しを重ねる割合（0～1）。
    float Ghost = 0.0f;
    // 明るく、コントラストを下げる割合（0～1）。
    float Wash = 0.0f;
    // 横帯の選び方を変える値。変わるたびに別の帯が選ばれる。
    float Seed = 0.0f;

    bool IsActive() const
    {
        return TearOffsetX != 0.0f || TearOffsetY != 0.0f || BandStrength > 0.0f || RgbSplit > 0.0f || Ghost > 0.0f || Wash > 0.0f;
    }
};

/// 表示用の色（sRGB 変換後）を乱して出力する。入出力画像だけを借用し、ゲームの状態は知らない。
class ScreenGlitchPass final
{
public:
    HRESULT Initialize(Renderer& renderer);
    void Shutdown();
    void SetParameters(const ScreenGlitchParameters& parameters) { m_Parameters = parameters; }
    bool IsActive() const { return m_Parameters.IsActive(); }
    HRESULT Execute(Renderer& renderer, ID3D11ShaderResourceView* input, ID3D11RenderTargetView* output,
        UINT width, UINT height);

private:
    ScreenGlitchParameters m_Parameters;
    FullscreenPass m_Pass;
};
