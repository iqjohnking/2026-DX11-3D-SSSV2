#include "Graphics/Passes/PostProcess/ColorGradingPass.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace
{
    struct ColorGradingBufferData
    {
        float Enabled;
        float Contrast;
        float Saturation;
        float Temperature;
    };
    static_assert(sizeof(ColorGradingBufferData) == 16);
    static_assert(offsetof(ColorGradingBufferData, Contrast) == 4);
    static_assert(offsetof(ColorGradingBufferData, Saturation) == 8);
    static_assert(offsetof(ColorGradingBufferData, Temperature) == 12);
}

HRESULT ColorGradingPass::Initialize(Renderer& renderer)
{
    Shutdown();
    return m_Pass.Initialize(renderer, "shader/ColorGradingPS.cso", sizeof(ColorGradingBufferData));
}

void ColorGradingPass::Shutdown()
{
    m_Pass.Shutdown();
    m_Settings = {};
}

ColorGradingSettings ColorGradingPass::SanitizeSettings(ColorGradingSettings settings)
{
    settings.Contrast = std::isfinite(settings.Contrast) ? std::clamp(settings.Contrast, 0.0f, 2.0f) : 1.0f;
    settings.Saturation = std::isfinite(settings.Saturation) ? std::clamp(settings.Saturation, 0.0f, 2.0f) : 1.0f;
    settings.Temperature = std::isfinite(settings.Temperature) ? std::clamp(settings.Temperature, -1.0f, 1.0f) : 0.0f;
    return settings;
}

HRESULT ColorGradingPass::Execute(Renderer& renderer, ID3D11ShaderResourceView* input,
    ID3D11RenderTargetView* output, UINT width, UINT height)
{
    const ColorGradingBufferData data{m_Settings.IsEnabled ? 1.0f : 0.0f,
        m_Settings.Contrast, m_Settings.Saturation, m_Settings.Temperature};
    return m_Pass.Execute(renderer, input, output, width, height, &data);
}
