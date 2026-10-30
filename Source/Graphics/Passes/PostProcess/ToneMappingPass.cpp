#include "Graphics/Passes/PostProcess/ToneMappingPass.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace
{
    struct ToneMappingBufferData
    {
        float Exposure;
        float Enabled;
        float Padding[2]{};
    };
    static_assert(sizeof(ToneMappingBufferData) == 16);
    static_assert(offsetof(ToneMappingBufferData, Enabled) == 4);
}

HRESULT ToneMappingPass::Initialize(Renderer& renderer)
{
    Shutdown();
    return m_Pass.Initialize(renderer, "shader/ToneMappingPS.cso", sizeof(ToneMappingBufferData));
}

void ToneMappingPass::Shutdown()
{
    m_Pass.Shutdown();
    m_Settings = {};
}

ToneMappingSettings ToneMappingPass::SanitizeSettings(ToneMappingSettings settings)
{
    settings.Exposure = std::isfinite(settings.Exposure)
        ? std::clamp(settings.Exposure, 0.01f, 16.0f) : ToneMappingSettings{}.Exposure;
    return settings;
}

HRESULT ToneMappingPass::Execute(Renderer& renderer, ID3D11ShaderResourceView* input,
    ID3D11RenderTargetView* output, UINT width, UINT height)
{
    const ToneMappingBufferData data{m_Settings.Exposure, m_Settings.IsEnabled ? 1.0f : 0.0f};
    return m_Pass.Execute(renderer, input, output, width, height, &data);
}
