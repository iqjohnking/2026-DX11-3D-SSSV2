#include "Graphics/Passes/PostProcess/FxaaPass.h"

#include <cstddef>

namespace
{
    struct FxaaBufferData
    {
        float TexelSize[2];
        float Enabled;
        float Padding = 0.0f;
    };
    static_assert(sizeof(FxaaBufferData) == 16);
    static_assert(offsetof(FxaaBufferData, Enabled) == 8);
}

HRESULT FxaaPass::Initialize(Renderer& renderer)
{
    Shutdown();
    return m_Pass.Initialize(renderer, "shader/FxaaPS.cso", sizeof(FxaaBufferData));
}

void FxaaPass::Shutdown()
{
    m_Pass.Shutdown();
    m_Settings = {};
}

HRESULT FxaaPass::Execute(Renderer& renderer, ID3D11ShaderResourceView* input,
    ID3D11RenderTargetView* output, UINT width, UINT height)
{
    if (width == 0 || height == 0) return E_INVALIDARG;

    // 入力は表示用 sRGB。輝度差の判定と補間を知覚に近い空間で行う。
    const FxaaBufferData data{{1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)}, m_Settings.IsEnabled ? 1.0f : 0.0f};
    return m_Pass.Execute(renderer, input, output, width, height, &data);
}
