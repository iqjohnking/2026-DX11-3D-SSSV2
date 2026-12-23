#include "Graphics/Passes/PostProcess/PostProcessPipeline.h"

#include "Camera/Camera.h"
#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Texture.h"
#include "Graphics/Material/ColorSpace.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace
{
    struct SkyboxBuffer
    {
        DirectX::SimpleMath::Matrix InverseViewProjection;
        DirectX::SimpleMath::Vector4 InverseRenderSize;
        DirectX::SimpleMath::Vector4 NightSky;
        DirectX::SimpleMath::Vector4 Background;
    };
    static_assert(sizeof(SkyboxBuffer) == 112);
    static_assert(offsetof(SkyboxBuffer, InverseRenderSize) == 64);

    static_assert(offsetof(SkyboxBuffer, NightSky) == 80);
    static_assert(offsetof(SkyboxBuffer, Background) == 96);

    struct FogBuffer
    {
        DirectX::SimpleMath::Matrix InverseViewProjection;
        DirectX::SimpleMath::Vector3 CameraPosition;
        float DistanceStart;
        DirectX::SimpleMath::Vector3 BackgroundColor;
        float DistanceEnd;
        DirectX::SimpleMath::Vector3 HeightFogColor;
        float DistanceStrength;
        float Density;
        float HeightFalloff;
        float StartDistance;
        float MaxOpacity;
        float SkyDistance;
        float DustNoiseStrength;
        float DustNoiseScale;
        float DustNoiseStretch;
        DirectX::SimpleMath::Vector2 WindDirection;
        float NoisePhase;
        float NoisePeriod;
        DirectX::SimpleMath::Vector3 DustNoiseColor;
        float DustNoiseStartDistance;
    };
    static_assert(sizeof(FogBuffer) == 176);
    static_assert(offsetof(FogBuffer, DustNoiseColor) == 160);
    static_assert(offsetof(FogBuffer, DustNoiseStartDistance) == 172);
    static_assert(offsetof(FogBuffer, CameraPosition) == 64);
    static_assert(offsetof(FogBuffer, BackgroundColor) == 80);
    static_assert(offsetof(FogBuffer, HeightFogColor) == 96);
    static_assert(offsetof(FogBuffer, Density) == 112);
    static_assert(offsetof(FogBuffer, SkyDistance) == 128);
    static_assert(offsetof(FogBuffer, WindDirection) == 144);
    static_assert(offsetof(FogBuffer, NoisePeriod) == 156);
}

// ===== 準備 =====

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

    result = m_Ripple.Initialize(renderer);
    if (FAILED(result)) return result;

    result = m_RadialBlur.Initialize(renderer);
    if (FAILED(result)) return result;

    result = m_ScreenGlitch.Initialize(renderer);
    if (FAILED(result)) return result;

    result = m_OutputTransform.Initialize(renderer, "shader/OutputTransformPS.cso");
    if (FAILED(result)) return result;

    result = m_Skybox.Initialize(renderer, "shader/SkyboxPS.cso", sizeof(SkyboxBuffer));
    if (FAILED(result)) return result;

    return m_Fog.Initialize(renderer, "shader/FogPS.cso", sizeof(FogBuffer));
}

HRESULT PostProcessPipeline::ApplyFog(Renderer& renderer, const Camera& camera, const FogData& fog)
{
    const DistanceFogSettings& distance = fog.Distance;
    const HeightFogSettings& heightFog = fog.HeightFog;
    const bool hasHeightFog = heightFog.Density > 0.0f && heightFog.MaxOpacity > 0.0f;
    const DustNoiseSettings& noise = fog.DustNoise;
    if (distance.Strength <= 0.0f && !hasHeightFog && noise.Strength <= 0.0f) return S_OK;

    ID3D11DeviceContext* context = renderer.GetContext();
    ID3D11ShaderResourceView* depth = renderer.GetDepthShaderResource();
    if (!context || !depth) return E_UNEXPECTED;

    const UINT width = m_Scene.GetWidth(), height = m_Scene.GetHeight();
    const DirectX::SimpleMath::Matrix viewProjection =
        camera.GetViewMatrix() * camera.GetProjectionMatrix(static_cast<float>(width) / static_cast<float>(height));
    const FogBuffer data{viewProjection.Invert(), camera.GetPosition(), distance.Start,
        fog.BackgroundColor, distance.End, heightFog.Color, distance.Strength,
        heightFog.Density, heightFog.HeightFalloff, heightFog.StartDistance, heightFog.MaxOpacity,
        heightFog.SkyDistance, noise.Strength, noise.Scale, noise.Stretch,
        fog.WindDirection, fog.NoisePhase, FogData::kNoisePeriod, noise.Color, noise.StartDistance};
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> previousRasterizer;
    context->RSGetState(previousRasterizer.GetAddressOf());
    // 全画面パスは深度を外して描くので、同じ深度を読める。結果を別の画像へ書き、描画先と入れ替える。
    const HRESULT result = m_Fog.Execute(renderer, m_Scene.GetView(), m_WorkA.GetTarget(), width, height, &data, depth);
    if (SUCCEEDED(result))
    {
        std::swap(m_Scene, m_WorkA);
    }
    ID3D11RenderTargetView* target = m_Scene.GetTarget();
    context->OMSetRenderTargets(1, &target, renderer.GetDepthTarget());
    context->RSSetState(previousRasterizer.Get());
    return result;
}

ID3D11ShaderResourceView* PostProcessPipeline::CaptureSceneColor(Renderer& renderer)
{
    ID3D11DeviceContext* context = renderer.GetContext();
    ID3D11RenderTargetView* sceneTarget = m_Scene.GetTarget();
    ID3D11RenderTargetView* copyTarget = m_WorkB.GetTarget();
    if (!context || !sceneTarget || !copyTarget) return nullptr;

    Microsoft::WRL::ComPtr<ID3D11Resource> scene;
    Microsoft::WRL::ComPtr<ID3D11Resource> copy;
    sceneTarget->GetResource(scene.GetAddressOf());
    copyTarget->GetResource(copy.GetAddressOf());
    // WorkB は後処理が始まるまで空いている。屈折からは描画先と別の画像を読む。
    context->CopyResource(copy.Get(), scene.Get());
    return m_WorkB.GetView();
}

// ===== 開始 =====

HRESULT PostProcessPipeline::BeginScene(Renderer& renderer,
    const SkyData& sky, const Camera* camera)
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
    const DirectX::SimpleMath::Color background = sky.BackgroundColor.value_or(ColorSpace::SrgbToLinear(DirectX::SimpleMath::Color(
        Renderer::kBackgroundColor[0], Renderer::kBackgroundColor[1],
        Renderer::kBackgroundColor[2], Renderer::kBackgroundColor[3])));
    const DirectX::SimpleMath::Vector3& nightSky = sky.NightColor;
    const DirectX::SimpleMath::Vector3 backgroundRgb(background.x, background.y, background.z);
    const DirectX::SimpleMath::Vector3 clear = DirectX::SimpleMath::Vector3::Lerp(backgroundRgb, nightSky, sky.Night);
    const float clearColor[] = {clear.x, clear.y, clear.z, background.w};
    context->ClearRenderTargetView(target, clearColor);
    if (sky.TextureMap && camera && sky.Opacity > 0.0f)
    {
        const float renderWidth = static_cast<float>(width);
        const float renderHeight = static_cast<float>(height);
        DirectX::SimpleMath::Matrix view = camera->GetViewMatrix();
        // 回転だけを使い、カメラが移動しても空は動かさない。
        view.Translation(DirectX::SimpleMath::Vector3::Zero);
        const DirectX::SimpleMath::Matrix projection = camera->GetProjectionMatrix(renderWidth / renderHeight);
        const SkyboxBuffer data{(view * projection).Invert(), {1.0f / renderWidth, 1.0f / renderHeight, 0.0f, 0.0f},
            {nightSky.x, nightSky.y, nightSky.z, sky.Night}, {clear.x, clear.y, clear.z, sky.Opacity}};
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> previousRasterizer;
        context->RSGetState(previousRasterizer.GetAddressOf());
        result = m_Skybox.Execute(renderer, sky.TextureMap->GetShaderResourceView(), target, width, height, &data);
        context->OMSetRenderTargets(1, &target, renderer.GetDepthTarget());
        context->RSSetState(previousRasterizer.Get());
        if (FAILED(result)) return result;
    }
    return S_OK;
}

// ===== 終了 =====

void PostProcessPipeline::Shutdown()
{
    m_Fog.Shutdown();
    m_Skybox.Shutdown();
    m_OutputTransform.Shutdown();
    m_ScreenGlitch.Shutdown();
    m_RadialBlur.Shutdown();
    m_Ripple.Shutdown();
    m_Fxaa.Shutdown();
    m_ColorGrading.Shutdown();
    m_ToneMapping.Shutdown();
    m_Bloom.Shutdown();
    m_WorkB.Reset();
    m_WorkA.Reset();
    m_Scene.Reset();
}

// ===== 細部 =====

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
    // 波紋・放射ぼかし・画面の乱れは FXAA の後に掛け、境を鈍らせない。
    const bool isFxaa = m_Fxaa.GetSettings().IsEnabled;
    const bool isRipple = m_Ripple.IsActive();
    const bool isBlur = m_RadialBlur.IsActive();
    const bool isGlitch = m_ScreenGlitch.IsActive();
    int remaining = static_cast<int>(isFxaa) + static_cast<int>(isRipple) + static_cast<int>(isBlur) + static_cast<int>(isGlitch);
    PostProcessTarget* current = m_ColorGrading.GetSettings().IsEnabled ? &m_WorkB : &m_WorkA;
    // 表示用変換の入力だった画像。変換の後は空くので、続く処理と交互に使う。
    PostProcessTarget* spare = m_ColorGrading.GetSettings().IsEnabled ? &m_WorkA : &m_WorkB;
    ID3D11RenderTargetView* const backBuffer = renderer.GetBackBufferTarget();
    result = m_OutputTransform.Execute(renderer, input, (remaining > 0) ? current->GetTarget() : backBuffer, width, height);
    if (FAILED(result)) return result;

    // 続く処理がある間は空いている画像へ書き、最後だけ画面へ書く。
    const auto nextOutput = [&]()
    {
        --remaining;
        return (remaining > 0) ? spare->GetTarget() : backBuffer;
    };
    if (isFxaa)
    {
        result = m_Fxaa.Execute(renderer, current->GetView(), nextOutput(), width, height);
        if (FAILED(result)) return result;
        std::swap(current, spare);
    }
    if (isRipple)
    {
        result = m_Ripple.Execute(renderer, current->GetView(), nextOutput(), width, height);
        if (FAILED(result)) return result;
        std::swap(current, spare);
    }
    if (isBlur)
    {
        result = m_RadialBlur.Execute(renderer, current->GetView(), nextOutput(), width, height);
        if (FAILED(result)) return result;
        std::swap(current, spare);
    }
    if (isGlitch)
    {
        result = m_ScreenGlitch.Execute(renderer, current->GetView(), nextOutput(), width, height);
        if (FAILED(result)) return result;
    }
    renderer.BindBackBuffer();
    return S_OK;
}
