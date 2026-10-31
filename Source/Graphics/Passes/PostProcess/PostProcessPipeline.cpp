#include "Graphics/Passes/PostProcess/PostProcessPipeline.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ColorSpace.h"

HRESULT PostProcessPipeline::Initialize(Renderer& renderer)
{
    Shutdown();
    HRESULT result = m_Bloom.Initialize(renderer);
    if (FAILED(result)) return result;

    result = m_ToneMapping.Initialize(renderer);
    if (FAILED(result)) return result;

    result = m_ColorGrading.Initialize(renderer);
    if (FAILED(result)) return result;

    result = m_Fxaa.Initialize(renderer);
    if (FAILED(result)) return result;

    return m_OutputTransform.Initialize(renderer, "shader/OutputTransformPS.cso");
}

void PostProcessPipeline::Shutdown()
{
    m_OutputTransform.Shutdown();
    m_Fxaa.Shutdown();
    m_ColorGrading.Shutdown();
    m_ToneMapping.Shutdown();
    m_Bloom.Shutdown();
    m_WorkB.Reset();
    m_WorkA.Reset();
    m_Scene.Reset();
}

HRESULT PostProcessPipeline::BeginScene(Renderer& renderer)
{
    ID3D11Device* device = renderer.GetDevice();
    ID3D11DeviceContext* context = renderer.GetContext();
    if (!device || !context || !renderer.GetDepthTarget()) return E_UNEXPECTED;

    const UINT width = renderer.GetWidth(), height = renderer.GetHeight();
    HRESULT result = m_Scene.EnsureSize(device, width, height);
    if (FAILED(result)) return result;

    result = m_WorkA.EnsureSize(device, width, height);
    if (FAILED(result)) return result;

    result = m_WorkB.EnsureSize(device, width, height);
    if (FAILED(result)) return result;

    ID3D11RenderTargetView* target = m_Scene.GetTarget();
    context->OMSetRenderTargets(1, &target, renderer.GetDepthTarget());
    const DirectX::SimpleMath::Color background = ColorSpace::SrgbToLinear(DirectX::SimpleMath::Color(
        Renderer::kBackgroundColor[0], Renderer::kBackgroundColor[1],
        Renderer::kBackgroundColor[2], Renderer::kBackgroundColor[3]));
    const float clearColor[] = {background.x, background.y, background.z, background.w};
    context->ClearRenderTargetView(target, clearColor);
    return S_OK;
}

HRESULT PostProcessPipeline::Execute(Renderer& renderer)
{
    const UINT width = m_Scene.GetWidth(), height = m_Scene.GetHeight();
    ID3D11ShaderResourceView* input = m_Scene.GetView();
    HRESULT result = S_OK;
    // HDR の明部を加算してから、SDR 範囲へ圧縮する。
    if (m_Bloom.GetSettings().IsEnabled && m_Bloom.GetSettings().Intensity > 0.0f)
    {
        result = m_Bloom.Execute(renderer, input, m_WorkA.GetTarget(), width, height);
        if (FAILED(result)) return result;

        input = m_WorkA.GetView();
    }
    result = m_ToneMapping.Execute(renderer, input, m_WorkB.GetTarget(), width, height);
    if (FAILED(result)) return result;

    input = m_WorkB.GetView();
    if (m_ColorGrading.GetSettings().IsEnabled)
    {
        result = m_ColorGrading.Execute(renderer, input, m_WorkA.GetTarget(), width, height);
        if (FAILED(result)) return result;

        input = m_WorkA.GetView();
    }
    // sRGB 変換は一度だけ。FXAA は表示用の輝度差を使い、UI より前に処理する。
    PostProcessTarget& displayTarget = m_ColorGrading.GetSettings().IsEnabled ? m_WorkB : m_WorkA;
    ID3D11RenderTargetView* output = renderer.GetBackBufferTarget();
    if (m_Fxaa.GetSettings().IsEnabled)
    {
        output = displayTarget.GetTarget();
    }
    result = m_OutputTransform.Execute(renderer, input, output, width, height);
    if (FAILED(result)) return result;

    if (m_Fxaa.GetSettings().IsEnabled)
    {
        result = m_Fxaa.Execute(renderer, displayTarget.GetView(), renderer.GetBackBufferTarget(), width, height);
        if (FAILED(result)) return result;
    }
    renderer.BindBackBuffer();
    return S_OK;
}
