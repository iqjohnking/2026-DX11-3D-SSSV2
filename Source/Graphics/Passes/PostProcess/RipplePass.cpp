#include "Graphics/Passes/PostProcess/RipplePass.h"

namespace
{
    struct RippleBufferData
    {
        float CenterX;
        float CenterY;
        float Radius;
        float Width;
        float Strength;
        float Padding[3];
    };
    static_assert(sizeof(RippleBufferData) == 32);
}

HRESULT RipplePass::Initialize(Renderer& renderer)
{
    Shutdown();
    return m_Pass.Initialize(renderer, "shader/RipplePS.cso", sizeof(RippleBufferData));
}

void RipplePass::Shutdown()
{
    m_Pass.Shutdown();
    m_Parameters = {};
}

HRESULT RipplePass::Execute(Renderer& renderer, ID3D11ShaderResourceView* input,
    ID3D11RenderTargetView* output, UINT width, UINT height)
{
    const RippleParameters& p = m_Parameters;
    const RippleBufferData data{p.Center.x, p.Center.y, p.Radius, p.Width, p.Strength, {}};
    return m_Pass.Execute(renderer, input, output, width, height, &data);
}
