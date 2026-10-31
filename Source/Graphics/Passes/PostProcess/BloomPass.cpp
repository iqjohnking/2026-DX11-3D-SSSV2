#include "Graphics/Passes/PostProcess/BloomPass.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "Graphics/Device/Renderer.h"

namespace
{
    struct BloomBufferData
    {
        float TexelSize[2];
        float Direction[2]{};
        float Threshold;
        float Intensity;
        float ExtractMaxChannel = 0.0f;
        float Padding = 0.0f;
    };
    static_assert(sizeof(BloomBufferData) == 32);
    static_assert(offsetof(BloomBufferData, Direction) == 8);
    static_assert(offsetof(BloomBufferData, Threshold) == 16);
    static_assert(offsetof(BloomBufferData, Intensity) == 20);
    static_assert(offsetof(BloomBufferData, ExtractMaxChannel) == 24);
}

HRESULT BloomPass::Initialize(Renderer& renderer)
{
    Shutdown();
    HRESULT result = m_Extract.Initialize(renderer, "shader/BloomExtractPS.cso", sizeof(BloomBufferData));
    if (FAILED(result)) return result;

    result = m_Blur.Initialize(renderer, "shader/BloomBlurPS.cso", sizeof(BloomBufferData));
    if (FAILED(result)) return result;

    return m_Composite.Initialize(renderer, "shader/BloomCompositePS.cso", sizeof(BloomBufferData));
}

void BloomPass::Shutdown()
{
    m_Composite.Shutdown();
    m_Blur.Shutdown();
    m_Extract.Shutdown();
    m_BlurB.Reset();
    m_BlurA.Reset();
    m_Settings = {};
}

BloomSettings BloomPass::SanitizeSettings(BloomSettings settings)
{
    settings.Threshold = std::isfinite(settings.Threshold) ? std::clamp(settings.Threshold, 0.0f, 16.0f) : 0.0f;
    settings.Intensity = std::isfinite(settings.Intensity) ? std::clamp(settings.Intensity, 0.0f, 8.0f) : 0.0f;
    settings.BlurIterations = std::clamp(settings.BlurIterations, 1, 16);
    return settings;
}

HRESULT BloomPass::Execute(Renderer& renderer, ID3D11ShaderResourceView* input,
    ID3D11RenderTargetView* output, UINT width, UINT height)
{
    if (!input || !output || width == 0 || height == 0) return E_INVALIDARG;

    const UINT blurWidth = std::max(1u, width / 2u);
    const UINT blurHeight = std::max(1u, height / 2u);
    HRESULT result = m_BlurA.EnsureSize(renderer.GetDevice(), blurWidth, blurHeight);
    if (FAILED(result)) return result;

    result = m_BlurB.EnsureSize(renderer.GetDevice(), blurWidth, blurHeight);
    if (FAILED(result)) return result;

    BloomBufferData data{{1.0f / static_cast<float>(blurWidth), 1.0f / static_cast<float>(blurHeight)}, {}, m_Settings.Threshold,
        m_Settings.IsEnabled ? m_Settings.Intensity : 0.0f, m_Settings.IsMaxChannelExtractionEnabled ? 1.0f : 0.0f};
    result = m_Extract.Execute(renderer, input, m_BlurA.GetTarget(), blurWidth, blurHeight, &data);
    if (FAILED(result)) return result;

    for (int iteration = 0; iteration < m_Settings.BlurIterations; ++iteration)
    {
        data.Direction[0] = 1.0f;
        data.Direction[1] = 0.0f;
        result = m_Blur.Execute(renderer, m_BlurA.GetView(), m_BlurB.GetTarget(), blurWidth, blurHeight, &data);
        if (FAILED(result)) return result;

        data.Direction[0] = 0.0f;
        data.Direction[1] = 1.0f;
        result = m_Blur.Execute(renderer, m_BlurB.GetView(), m_BlurA.GetTarget(), blurWidth, blurHeight, &data);
        if (FAILED(result)) return result;
    }
    data.TexelSize[0] = 1.0f / static_cast<float>(width);
    data.TexelSize[1] = 1.0f / static_cast<float>(height);
    return m_Composite.Execute(renderer, input, output, width, height, &data, m_BlurA.GetView());
}
