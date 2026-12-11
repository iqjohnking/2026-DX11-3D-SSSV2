#include "Graphics/Passes/PostProcess/RadialBlurPass.h"

namespace
{
    struct RadialBlurBufferData
    {
        float Strength;
        float Padding[3];
    };
    static_assert(sizeof(RadialBlurBufferData) == 16);
}

HRESULT RadialBlurPass::Initialize(Renderer& renderer)
{
    Shutdown();
    return m_Pass.Initialize(renderer, "shader/RadialBlurPS.cso", sizeof(RadialBlurBufferData));
}

void RadialBlurPass::Shutdown()
{
    m_Pass.Shutdown();
    m_Strength = 0.0f;
}

HRESULT RadialBlurPass::Execute(Renderer& renderer, ID3D11ShaderResourceView* input,
    ID3D11RenderTargetView* output, UINT width, UINT height)
{
    const RadialBlurBufferData data{m_Strength, {}};
    return m_Pass.Execute(renderer, input, output, width, height, &data);
}
