#include "Graphics/Passes/PostProcess/ScreenGlitchPass.h"

#include <cstddef>

namespace
{
    struct ScreenGlitchBufferData
    {
        float TearOffsetX;
        float TearOffsetY;
        float TearLine;
        float BandStrength;
        float RgbSplit;
        float Ghost;
        float Wash;
        float Seed;
    };
    static_assert(sizeof(ScreenGlitchBufferData) == 32);
    static_assert(offsetof(ScreenGlitchBufferData, RgbSplit) == 16);
}

HRESULT ScreenGlitchPass::Initialize(Renderer& renderer)
{
    Shutdown();
    return m_Pass.Initialize(renderer, "shader/ScreenGlitchPS.cso", sizeof(ScreenGlitchBufferData));
}

void ScreenGlitchPass::Shutdown()
{
    m_Pass.Shutdown();
    m_Parameters = {};
}

HRESULT ScreenGlitchPass::Execute(Renderer& renderer, ID3D11ShaderResourceView* input,
    ID3D11RenderTargetView* output, UINT width, UINT height)
{
    const ScreenGlitchParameters& p = m_Parameters;
    const ScreenGlitchBufferData data{p.TearOffsetX, p.TearOffsetY, p.TearLine, p.BandStrength, p.RgbSplit, p.Ghost, p.Wash, p.Seed};
    return m_Pass.Execute(renderer, input, output, width, height, &data);
}
