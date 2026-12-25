#include "Graphics/Device/Renderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <string>
#include <utility>

#include <dxgi1_6.h>

#include "Camera/Camera.h"

#include "Graphics/Material/InstanceOverride.h"
#include "Graphics/Material/OutlineSettings.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/ShaderSlots.h"
#include "Graphics/Material/Texture.h"
#include "Graphics/Text/TextRenderer.h"

#include "Resource/ResourceManager.h"

namespace
{
    // 有限なら 0 以上に収め、有限でなければ fallback を使う。
    float NonNegativeOr(float value, float fallback)
    {
        if (std::isfinite(value))
        {
            return std::max(value, 0.0f);
        }
        return fallback;
    }
}

// ===== 準備 =====

Renderer::Renderer() = default;

Renderer::~Renderer() = default;

std::shared_ptr<Renderer> Renderer::GetInstance()
{
    static std::shared_ptr<Renderer> instance(new Renderer());
    return instance;
}

HRESULT Renderer::Initialize(HWND window, UINT width, UINT height)
{
    if (m_SwapChain)
    {
        return S_OK;
    }
    m_Width = width;
    m_Height = height;
    m_OutputWidth = width;
    m_OutputHeight = height;

    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    HRESULT result = CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()));
    if (FAILED(result))
    {
        return result;
    }
    Microsoft::WRL::ComPtr<IDXGIFactory6> preferredFactory;
    factory.As(&preferredFactory);

    // 高性能順で列挙し、DX11 に対応するハードウェアを選ぶ。
    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    constexpr D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0 };
    for (UINT index = 0; ; ++index)
    {
        adapter.Reset();
        result = preferredFactory
            ? preferredFactory->EnumAdapterByGpuPreference(
                index,
                DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                IID_PPV_ARGS(adapter.GetAddressOf()))
            : factory->EnumAdapters1(index, adapter.GetAddressOf());
        if (result == DXGI_ERROR_NOT_FOUND)
        {
            return DXGI_ERROR_UNSUPPORTED;
        }
        if (FAILED(result))
        {
            return result;
        }
        DXGI_ADAPTER_DESC1 adapterDescription{};
        if (FAILED(adapter->GetDesc1(&adapterDescription)) || (adapterDescription.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
        {
            continue;
        }
        if (SUCCEEDED(D3D11CreateDevice(
            adapter.Get(),
            D3D_DRIVER_TYPE_UNKNOWN,
            nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels,
            1,
            D3D11_SDK_VERSION,
            m_Device.GetAddressOf(),
            nullptr,
            m_Context.GetAddressOf())))
        {
            const int length = WideCharToMultiByte(CP_UTF8, 0, adapterDescription.Description, -1, nullptr, 0, nullptr, nullptr);
            if (length > 0)
            {
                m_AdapterName.resize(static_cast<size_t>(length));
                WideCharToMultiByte(
                    CP_UTF8,
                    0,
                    adapterDescription.Description,
                    -1,
                    m_AdapterName.data(),
                    length,
                    nullptr,
                    nullptr);
                m_AdapterName.pop_back();
            }
            break;
        }
        m_Device.Reset();
        m_Context.Reset();
    }

    DXGI_SWAP_CHAIN_DESC description{};
    description.BufferDesc.Width = width;
    description.BufferDesc.Height = height;
    description.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    description.SampleDesc.Count = 1;
    description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    description.BufferCount = 1;
    description.OutputWindow = window;
    description.Windowed = TRUE;
    // V1 と同じバックバッファ数と提示方式を使う。
    description.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    result = factory->CreateSwapChain(m_Device.Get(), &description, m_SwapChain.GetAddressOf());
    if (FAILED(result))
    {
        return result;
    }
    // 独占全画面への Alt+Enter 切り替えは使用しない。
    result = factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
    if (SUCCEEDED(result))
    {
        result = CreateOutputTarget();
    }
    if (SUCCEEDED(result))
    {
        result = CreateRenderTarget();
    }
    if (SUCCEEDED(result))
    {
        result = Create3DResources();
    }
    if (SUCCEEDED(result))
    {
        m_TextRenderer = std::make_unique<TextRenderer>();
        result = m_TextRenderer->Initialize(m_RenderSurface.Get());
    }
    if (FAILED(result))
    {
        Shutdown();
    }
    return result;
}

HRESULT Renderer::SetRenderSize(UINT width, UINT height)
{
    if (!m_Device || width == 0 || height == 0) return E_INVALIDARG;
    if (width == m_Width && height == m_Height) return S_OK;
    if (m_TextRenderer) m_TextRenderer->ReleaseRenderTarget();
    ID3D11ShaderResourceView* empty[2] = {nullptr, nullptr};
    m_Context->PSSetShaderResources(0, 2, empty);
    m_Context->OMSetRenderTargets(0, nullptr, nullptr);
    const UINT oldWidth = m_Width, oldHeight = m_Height;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> oldTarget = std::move(m_RenderTarget);
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> oldView = std::move(m_RenderView);
    Microsoft::WRL::ComPtr<IDXGISurface> oldSurface = std::move(m_RenderSurface);
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> oldDepth = std::move(m_DepthTarget);
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> oldReadOnlyDepth = std::move(m_ReadOnlyDepthTarget);
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> oldDepthResource = std::move(m_DepthShaderResource);
    m_Width = width;
    m_Height = height;
    HRESULT result = CreateRenderTarget();
    if (SUCCEEDED(result) && m_TextRenderer)
    {
        result = m_TextRenderer->RecreateRenderTarget(m_RenderSurface.Get());
    }
    if (FAILED(result))
    {
        m_Width = oldWidth;
        m_Height = oldHeight;
        m_RenderTarget = std::move(oldTarget);
        m_RenderView = std::move(oldView);
        m_RenderSurface = std::move(oldSurface);
        m_DepthTarget = std::move(oldDepth);
        m_ReadOnlyDepthTarget = std::move(oldReadOnlyDepth);
        m_DepthShaderResource = std::move(oldDepthResource);
        if (m_TextRenderer)
        {
            const HRESULT restoreResult = m_TextRenderer->RecreateRenderTarget(m_RenderSurface.Get());
            if (FAILED(restoreResult)) return restoreResult;
        }
    }
    return result;
}

HRESULT Renderer::Resize(UINT width, UINT height)
{
    if (!m_SwapChain || width == 0 || height == 0) return S_OK;
    if (m_OutputTarget && width == m_OutputWidth && height == m_OutputHeight) return S_OK;
    const UINT previousWidth = m_OutputWidth;
    const UINT previousHeight = m_OutputHeight;
    m_Context->OMSetRenderTargets(0, nullptr, nullptr);
    m_OutputTarget.Reset();
    HRESULT result = m_SwapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(result))
    {
        const HRESULT restoreResult = CreateOutputTarget();
        if (FAILED(restoreResult)) return restoreResult;
        return result;
    }
    result = CreateOutputTarget();
    if (FAILED(result))
    {
        const HRESULT resizeResult = m_SwapChain->ResizeBuffers(0, previousWidth, previousHeight, DXGI_FORMAT_UNKNOWN, 0);
        if (FAILED(resizeResult)) return resizeResult;

        const HRESULT restoreResult = CreateOutputTarget();
        if (FAILED(restoreResult)) return restoreResult;
        return result;
    }
    return S_OK;
}

// ===== 毎フレーム =====

// ----- フレームの始まりと終わり -----

HRESULT Renderer::BeginFrame()
{
    if (!m_RenderTarget || !m_DepthTarget)
    {
        return E_UNEXPECTED;
    }
    if (m_TextRenderer)
    {
        m_TextRenderer->BeginFrame();
    }
    ID3D11RenderTargetView* target = m_RenderTarget.Get();
    m_Context->OMSetRenderTargets(1, &target, m_DepthTarget.Get());
    D3D11_VIEWPORT viewport{};
    viewport.Width = static_cast<float>(m_Width);
    viewport.Height = static_cast<float>(m_Height);
    viewport.MaxDepth = 1.0f;
    m_Context->RSSetViewports(1, &viewport);
    m_Context->ClearRenderTargetView(target, kBackgroundColor);
    m_Context->ClearDepthStencilView(m_DepthTarget.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
    // 毎フレームの 3D 状態を明示し、前フレームの UI やオブジェクトの状態を引き継がない。
    SetDepthMode(DepthMode::ReadWrite);
    SetBlendMode(BlendMode::Opaque);
    SetCullMode(D3D11_CULL_BACK);
    SetTextureAddressMode(TextureAddressMode::Wrap);
    return S_OK;
}

HRESULT Renderer::DrawText()
{
    if (!m_TextRenderer || !m_Context || !m_RenderTarget)
    {
        return E_UNEXPECTED;
    }
    // DX11 と Direct2D は同じ画面を共有する。文字パスの前後だけ描画先を切り替える。
    m_Context->OMSetRenderTargets(0, nullptr, nullptr);
    const HRESULT result = m_TextRenderer->DrawPending(m_RenderSurface.Get());
    ID3D11RenderTargetView* target = m_RenderTarget.Get();
    m_Context->OMSetRenderTargets(1, &target, nullptr);
    return result;
}

HRESULT Renderer::Present()
{
    if (m_SwapChain)
    {
        return m_SwapChain->Present(0, 0);
    }
    return E_UNEXPECTED;
}

// ----- 描画段階の切り替え（Game が順に呼ぶ） -----

void Renderer::BeginOpaque(const Camera& camera)
{
    SetCamera(camera);
    SetDepthMode(DepthMode::ReadWrite);
    SetBlendMode(BlendMode::Opaque);
    SetCullMode(D3D11_CULL_BACK);
    SetTextureAddressMode(TextureAddressMode::Wrap);
}

void Renderer::BeginTransparent(const Camera& camera)
{
    SetCamera(camera);
    SetDepthMode(DepthMode::ReadOnly);
    SetBlendMode(BlendMode::Alpha);
    SetCullMode(D3D11_CULL_NONE);
    SetTextureAddressMode(TextureAddressMode::Clamp);
}

void Renderer::BeginWorldOverlay(const Camera& camera)
{
    // 後処理の後は、画面に 3D の深度を再び結んで重ねる。
    BindBackBuffer();
    BeginTransparent(camera);
}

void Renderer::BeginUI(const DirectX::SimpleMath::Vector2& offset)
{
    SetProjection2D(offset);
    SetDepthMode(DepthMode::Disabled);
    SetBlendMode(BlendMode::Alpha);
    SetCullMode(D3D11_CULL_NONE);
    SetTextureAddressMode(TextureAddressMode::Clamp);
}

bool Renderer::BeginLoadingScreen()
{
    if (!m_Context || !m_RenderTarget) return false;

    ID3D11RenderTargetView* target = m_RenderTarget.Get();
    constexpr float kBlack[] = {0.0f, 0.0f, 0.0f, 1.0f};
    m_Context->OMSetRenderTargets(1, &target, nullptr);
    m_Context->ClearRenderTargetView(target, kBlack);
    BeginUI();
    return true;
}

void Renderer::BindBackBuffer()
{
    if (!m_Context || !m_RenderTarget) return;

    ID3D11RenderTargetView* target = m_RenderTarget.Get();
    m_Context->OMSetRenderTargets(1, &target, m_DepthTarget.Get());
}

// ----- 描画の送出 -----

void Renderer::Draw(UINT vertexCount, UINT startVertex)
{
    if (!m_Context || vertexCount == 0) return;

    m_Context->Draw(vertexCount, startVertex);
}

void Renderer::DrawIndexed(UINT indexCount, UINT startIndex, INT baseVertex)
{
    if (!m_Context || indexCount == 0) return;

    m_Context->DrawIndexed(indexCount, startIndex, baseVertex);
}

void Renderer::DrawInstanced(UINT vertexCount, UINT instanceCount, UINT startVertex, UINT startInstance)
{
    if (!m_Context || vertexCount == 0 || instanceCount == 0) return;

    m_Context->DrawInstanced(vertexCount, instanceCount, startVertex, startInstance);
}

// ----- カメラと物体の行列 -----

void Renderer::SetCamera(const Camera& camera)
{
    m_CameraPosition = camera.GetPosition();
    m_Matrices.View = camera.GetViewMatrix();
    m_Matrices.Projection = camera.GetProjectionMatrix(static_cast<float>(m_Width) /
                                                       static_cast<float>(m_Height ? m_Height : 1));
}

void Renderer::SetViewProjection(const DirectX::SimpleMath::Matrix& view, const DirectX::SimpleMath::Matrix& projection)
{
    m_Matrices.View = view;
    m_Matrices.Projection = projection;
}

void Renderer::SetProjection2D(const DirectX::SimpleMath::Vector2& offset)
{
    // 左上原点のピクセル座標。画面サイズ変更後も現在の描画先を使用する。offset だけ全体を右下へずらす。
    m_Matrices.View = DirectX::SimpleMath::Matrix::Identity;
    m_Matrices.Projection = DirectX::SimpleMath::Matrix(DirectX::XMMatrixOrthographicOffCenterLH(
        -offset.x,
        static_cast<float>(m_Width ? m_Width : 1) - offset.x,
        static_cast<float>(m_Height ? m_Height : 1) - offset.y,
        -offset.y,
        0.0f,
        1.0f));
}

void Renderer::SetWorldMatrix(const DirectX::SimpleMath::Matrix& world)
{
    if (!m_Context || !m_MatrixBuffer)
    {
        return;
    }
    m_Matrices.World = world;
    m_Context->UpdateSubresource(m_MatrixBuffer.Get(), 0, nullptr, &m_Matrices, 0, 0);
    ID3D11Buffer* buffer = m_MatrixBuffer.Get();
    m_Context->VSSetConstantBuffers(ShaderSlots::WorldViewProjection, 1, &buffer);
}

void Renderer::SetInstanceOverride(const InstanceOverride& instanceOverride)
{
    if (!m_Context || !m_InstanceOverrideBuffer)
    {
        return;
    }
    m_Context->UpdateSubresource(m_InstanceOverrideBuffer.Get(), 0, nullptr, &instanceOverride, 0, 0);
    ID3D11Buffer* buffer = m_InstanceOverrideBuffer.Get();
    m_Context->PSSetConstantBuffers(ShaderSlots::InstanceOverride, 1, &buffer);
}

// ----- 光源と材質 -----

void Renderer::SetDirectionalLight(const DirectionalLightSettings& light)
{
    if (!m_Context || !m_LightBuffer) return;

    m_Context->UpdateSubresource(m_LightBuffer.Get(), 0, nullptr, &light, 0, 0);
    ID3D11Buffer* buffer = m_LightBuffer.Get();
    m_Context->PSSetConstantBuffers(ShaderSlots::Light, 1, &buffer);
}

void Renderer::SetToonParams(const ToonSettings& params)
{
    m_ToonParams = params;
    if (!m_Context || !m_ToonBuffer) return;

    m_Context->UpdateSubresource(m_ToonBuffer.Get(), 0, nullptr, &params, 0, 0);
    ID3D11Buffer* buffer = m_ToonBuffer.Get();
    m_Context->PSSetConstantBuffers(ShaderSlots::Toon, 1, &buffer);
}

void Renderer::BindToonForDraw()
{
    if (!m_Context || !m_ToonBuffer) return;

    ID3D11Buffer* buffer = m_ToonBuffer.Get();
    m_Context->PSSetConstantBuffers(ShaderSlots::Toon, 1, &buffer);
    ID3D11ShaderResourceView* emptyTexture = nullptr;
    SetFaceSDF({}, {}, {}, false, {}, false, 0.0f);
    m_Context->PSSetShaderResources(ShaderSlots::FaceSDFTexture, 1, &emptyTexture);
    m_Context->VSSetShaderResources(ShaderSlots::kFaceMaskTexture, 1, &emptyTexture);
    m_Context->PSSetShaderResources(ShaderSlots::kFaceMaskTexture, 1, &emptyTexture);
}

void Renderer::SetFaceSDF(
    const DirectX::SimpleMath::Vector3& forward,
    const DirectX::SimpleMath::Vector3& right,
    const DirectX::SimpleMath::Vector3& up,
    bool isEnabled,
    const DirectX::SimpleMath::Vector3& shadowOrigin,
    bool isCastShadowEnabled,
    float shadowSampleOffset)
{
    if (!m_Context || !m_FaceSDFBuffer) return;

    const FaceSDFBufferData data{
        {forward.x, forward.y, forward.z, 0.0f},
        {right.x, right.y, right.z, 0.0f},
        {up.x, up.y, up.z, 0.0f},
        {isEnabled ? 1.0f : 0.0f, isCastShadowEnabled ? 1.0f : 0.0f, shadowSampleOffset, 0.0f},
        {shadowOrigin.x, shadowOrigin.y, shadowOrigin.z, 1.0f}};
    m_Context->UpdateSubresource(m_FaceSDFBuffer.Get(), 0, nullptr, &data, 0, 0);
    ID3D11Buffer* buffer = m_FaceSDFBuffer.Get();
    m_Context->PSSetConstantBuffers(ShaderSlots::FaceSDF, 1, &buffer);
    ID3D11SamplerState* sampler = m_ClampSampler.Get();
    m_Context->PSSetSamplers(ShaderSlots::FaceSDFSampler, 1, &sampler);
}

void Renderer::SetModelOutline(const OutlineSettings& settings, bool isDrawingOutline, float faceScale)
{
    if (!m_Context || !m_OutlineBuffer)
    {
        return;
    }

    // 公開の外観データから、不正な数値を GPU へ渡さない。
    const OutlineSettings defaults;
    OutlineBufferData data;
    data.Color = {
        NonNegativeOr(settings.Color.x, defaults.Color.x),
        NonNegativeOr(settings.Color.y, defaults.Color.y),
        NonNegativeOr(settings.Color.z, defaults.Color.z),
        std::min(NonNegativeOr(settings.Color.w, defaults.Color.w), 1.0f)
    };
    data.NearDistance = NonNegativeOr(settings.NearDistance, defaults.NearDistance);
    data.FarDistance = std::max(
        data.NearDistance,
        NonNegativeOr(settings.FarDistance, defaults.FarDistance));
    data.NearExpansion = NonNegativeOr(settings.NearExpansion, defaults.NearExpansion);
    data.FarExpansion = NonNegativeOr(settings.FarExpansion, defaults.FarExpansion);
    data.DrawingEnabled = (settings.IsEnabled && isDrawingOutline) ? 1.0f : 0.0f;
    data.FaceScale = NonNegativeOr(faceScale, data.FaceScale);
    m_Context->UpdateSubresource(m_OutlineBuffer.Get(), 0, nullptr, &data, 0, 0);
    ID3D11Buffer* buffer = m_OutlineBuffer.Get();
    m_Context->VSSetConstantBuffers(ShaderSlots::kOutline, 1, &buffer);
    m_Context->PSSetConstantBuffers(ShaderSlots::kOutline, 1, &buffer);
}

void Renderer::BindAlphaDither(const AlphaDitherParams& params, float cameraOpacity)
{
    if (!m_Context || !m_AlphaDitherBuffer || !m_DitherTexture) return;

    const AlphaDitherBufferData data{
        {m_CameraPosition.x, m_CameraPosition.y, m_CameraPosition.z, 1.0f},
        params.NearFadeEnd, params.NearFadeStart, params.FarFadeStart, params.FarFadeEnd,
        static_cast<float>(m_Width), static_cast<float>(m_Height), params.DitherPatternSize, cameraOpacity};
    m_Context->UpdateSubresource(m_AlphaDitherBuffer.Get(), 0, nullptr, &data, 0, 0);
    ID3D11Buffer* buffer = m_AlphaDitherBuffer.Get();
    m_Context->PSSetConstantBuffers(ShaderSlots::AlphaDither, 1, &buffer);
    m_DitherTexture->SetGpu(ShaderSlots::DitherTexture);
}

void Renderer::BindAlphaDitherWithoutFarFade(float cameraOpacity)
{
    AlphaDitherParams params = m_DefaultAlphaDither;
    params.DisableFarFade();
    BindAlphaDither(params, cameraOpacity);
}

// ----- GPU の描画状態 -----

void Renderer::SetDepthMode(DepthMode mode)
{
    const size_t index = static_cast<size_t>(mode);
    if (m_Context && index < m_DepthStates.size())
    {
        m_DepthMode = mode;
        m_Context->OMSetDepthStencilState(m_DepthStates[index].Get(), m_StencilReference);
    }
}

void Renderer::SetStencilReference(UINT reference)
{
    m_StencilReference = reference;
    SetDepthMode(m_DepthMode);
}

void Renderer::SetBlendMode(BlendMode mode)
{
    const size_t index = static_cast<size_t>(mode);
    if (m_Context && index < m_BlendStates.size())
    {
        m_Context->OMSetBlendState(m_BlendStates[index].Get(), nullptr, 0xffffffff);
    }
}

void Renderer::SetCullMode(D3D11_CULL_MODE mode)
{
    if (m_Context && mode >= D3D11_CULL_NONE && mode <= D3D11_CULL_BACK)
    {
        m_Context->RSSetState(m_CullStates[static_cast<size_t>(mode) - 1].Get());
    }
}

void Renderer::SetTextureAddressMode(TextureAddressMode mode)
{
    if (!m_Context)
    {
        return;
    }
    ID3D11SamplerState* sampler = (mode == TextureAddressMode::Clamp) ? m_ClampSampler.Get() : m_Sampler.Get();
    m_Context->PSSetSamplers(ShaderSlots::DefaultSampler, 1, &sampler);
}

// ----- 法線の表示（Debug のみ） -----

#if defined(_DEBUG)
void Renderer::SetNormalDebug(bool isEnabled, float length)
{
    m_IsNormalDebugEnabled = isEnabled;
    if (!isEnabled || !m_Context || !m_NormalDebugBuffer)
    {
        return;
    }
    NormalDebugBufferData params;
    params.Length = std::isfinite(length) ? std::clamp(length, 0.005f, 0.2f) : params.Length;
    m_Context->UpdateSubresource(m_NormalDebugBuffer.Get(), 0, nullptr, &params, 0, 0);
}

void Renderer::DrawVertexNormals(UINT vertexCount, bool isSkinned)
{
    const std::shared_ptr<const Shader>& shader = isSkinned ? m_NormalDebugSkinnedShader : m_NormalDebugStaticShader;
    if (!m_IsNormalDebugEnabled || !m_Context || !shader || !m_NormalDebugBuffer || vertexCount == 0)
    {
        return;
    }

    // メッシュの頂点・World・骨行列をそのまま使い、CPU 側に姿勢のコピーを作らない。
    Microsoft::WRL::ComPtr<ID3D11VertexShader> previousVertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> previousPixelShader;
    Microsoft::WRL::ComPtr<ID3D11GeometryShader> previousGeometryShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> previousLayout;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> previousDepth;
    Microsoft::WRL::ComPtr<ID3D11BlendState> previousBlend;
    Microsoft::WRL::ComPtr<ID3D11Buffer> previousMatrices, previousNormalParams;
    D3D11_PRIMITIVE_TOPOLOGY previousTopology{};
    UINT stencilReference = 0, sampleMask = 0;
    float blendFactor[4]{};
    m_Context->VSGetShader(previousVertexShader.GetAddressOf(), nullptr, nullptr);
    m_Context->PSGetShader(previousPixelShader.GetAddressOf(), nullptr, nullptr);
    m_Context->GSGetShader(previousGeometryShader.GetAddressOf(), nullptr, nullptr);
    m_Context->IAGetInputLayout(previousLayout.GetAddressOf());
    m_Context->IAGetPrimitiveTopology(&previousTopology);
    m_Context->OMGetDepthStencilState(previousDepth.GetAddressOf(), &stencilReference);
    m_Context->OMGetBlendState(previousBlend.GetAddressOf(), blendFactor, &sampleMask);
    m_Context->GSGetConstantBuffers(ShaderSlots::WorldViewProjection, 1, previousMatrices.GetAddressOf());
    m_Context->GSGetConstantBuffers(ShaderSlots::kNormalDebug, 1, previousNormalParams.GetAddressOf());

    shader->SetGpu();
    ID3D11Buffer* matrices = m_MatrixBuffer.Get();
    ID3D11Buffer* normalParams = m_NormalDebugBuffer.Get();
    m_Context->GSSetConstantBuffers(ShaderSlots::WorldViewProjection, 1, &matrices);
    m_Context->GSSetConstantBuffers(ShaderSlots::kNormalDebug, 1, &normalParams);
    // 法線描画だけ深度を書かない。ステンシル参照値の更新に使う深度モードは変えない。
    m_Context->OMSetDepthStencilState(m_DepthStates[static_cast<size_t>(DepthMode::ReadOnly)].Get(), stencilReference);
    SetBlendMode(BlendMode::Opaque);
    m_Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    Draw(vertexCount);

    // 次のメッシュ・半透明オブジェクト・UI へ線用 Shader や深度設定を残さない。
    m_Context->VSSetShader(previousVertexShader.Get(), nullptr, 0);
    m_Context->PSSetShader(previousPixelShader.Get(), nullptr, 0);
    m_Context->GSSetShader(previousGeometryShader.Get(), nullptr, 0);
    m_Context->IASetInputLayout(previousLayout.Get());
    m_Context->IASetPrimitiveTopology(previousTopology);
    m_Context->OMSetDepthStencilState(previousDepth.Get(), stencilReference);
    m_Context->OMSetBlendState(previousBlend.Get(), blendFactor, sampleMask);
    matrices = previousMatrices.Get();
    normalParams = previousNormalParams.Get();
    m_Context->GSSetConstantBuffers(ShaderSlots::WorldViewProjection, 1, &matrices);
    m_Context->GSSetConstantBuffers(ShaderSlots::kNormalDebug, 1, &normalParams);
}

#endif

// ===== 終了 =====

void Renderer::Shutdown()
{
    // 文字のバックバッファ参照を DX11 資源より先に解放する。
    m_TextRenderer.reset();
    if (m_Context)
    {
        m_Context->ClearState();
        m_Context->Flush();
    }
    m_RenderTarget.Reset();
    m_OutputTarget.Reset();
    m_RenderView.Reset();
    m_RenderSurface.Reset();
    m_DepthTarget.Reset();
    m_ReadOnlyDepthTarget.Reset();
    m_DepthShaderResource.Reset();
    m_MatrixBuffer.Reset();
    m_InstanceOverrideBuffer.Reset();
    m_OutlineBuffer.Reset();
    m_LightBuffer.Reset();
    m_ToonBuffer.Reset();
    m_FaceSDFBuffer.Reset();
    m_AlphaDitherBuffer.Reset();
    m_DitherTexture.reset();
#if defined(_DEBUG)
    m_NormalDebugStaticShader.reset();
    m_NormalDebugSkinnedShader.reset();
    m_NormalDebugBuffer.Reset();
    m_IsNormalDebugEnabled = false;
#endif
    m_ToonParams = {};
    for (Microsoft::WRL::ComPtr<ID3D11DepthStencilState>& state : m_DepthStates)
    {
        state.Reset();
    }
    for (Microsoft::WRL::ComPtr<ID3D11BlendState>& state : m_BlendStates)
    {
        state.Reset();
    }
    for (Microsoft::WRL::ComPtr<ID3D11RasterizerState>& state : m_CullStates)
    {
        state.Reset();
    }
    m_Sampler.Reset();
    m_ClampSampler.Reset();
    m_CameraPosition = {};
    m_Matrices = {};
    m_SwapChain.Reset();
    m_Context.Reset();
    m_Device.Reset();
    m_AdapterName.clear();
    m_Width = 0;
    m_Height = 0;
    m_OutputWidth = 0;
    m_OutputHeight = 0;
}

// ===== 細部 =====

HRESULT Renderer::CreateOutputTarget()
{
    Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuffer;
    HRESULT result = m_SwapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()));
    if (FAILED(result)) return result;
    result = m_Device->CreateRenderTargetView(backBuffer.Get(), nullptr, m_OutputTarget.GetAddressOf());
    if (SUCCEEDED(result))
    {
        D3D11_TEXTURE2D_DESC desc{};
        backBuffer->GetDesc(&desc);
        m_OutputWidth = desc.Width;
        m_OutputHeight = desc.Height;
    }
    return result;
}

HRESULT Renderer::CreateRenderTarget()
{
    D3D11_TEXTURE2D_DESC colorDesc{};
    colorDesc.Width = m_Width;
    colorDesc.Height = m_Height;
    colorDesc.MipLevels = 1;
    colorDesc.ArraySize = 1;
    colorDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    colorDesc.SampleDesc.Count = 1;
    colorDesc.Usage = D3D11_USAGE_DEFAULT;
    colorDesc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    HRESULT result = m_Device->CreateTexture2D(&colorDesc, nullptr, texture.GetAddressOf());
    if (FAILED(result)) return result;
    result = m_Device->CreateRenderTargetView(texture.Get(), nullptr, m_RenderTarget.GetAddressOf());
    if (FAILED(result)) return result;
    result = m_Device->CreateShaderResourceView(texture.Get(), nullptr, m_RenderView.GetAddressOf());
    if (FAILED(result)) return result;
    result = texture.As(&m_RenderSurface);
    if (FAILED(result)) return result;
    D3D11_TEXTURE2D_DESC depthDesc{};
    depthDesc.Width = m_Width;
    depthDesc.Height = m_Height;
    depthDesc.MipLevels = 1;
    depthDesc.ArraySize = 1;
    // 粒子が深度を読めるよう型なしで作り、書き込み用・読み取り専用の深度と画像の三つの見方を用意する。
    depthDesc.Format = DXGI_FORMAT_R24G8_TYPELESS;
    depthDesc.SampleDesc.Count = 1;
    depthDesc.Usage = D3D11_USAGE_DEFAULT;
    depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> depthTexture;
    result = m_Device->CreateTexture2D(&depthDesc, nullptr, depthTexture.GetAddressOf());
    if (FAILED(result))
    {
        return result;
    }
    D3D11_DEPTH_STENCIL_VIEW_DESC depthView{};
    depthView.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depthView.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    result = m_Device->CreateDepthStencilView(depthTexture.Get(), &depthView, m_DepthTarget.GetAddressOf());
    if (FAILED(result))
    {
        return result;
    }
    depthView.Flags = D3D11_DSV_READ_ONLY_DEPTH | D3D11_DSV_READ_ONLY_STENCIL;
    result = m_Device->CreateDepthStencilView(depthTexture.Get(), &depthView, m_ReadOnlyDepthTarget.GetAddressOf());
    if (FAILED(result))
    {
        return result;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC depthResource{};
    depthResource.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    depthResource.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    depthResource.Texture2D.MipLevels = 1;
    return m_Device->CreateShaderResourceView(depthTexture.Get(), &depthResource, m_DepthShaderResource.GetAddressOf());
}

HRESULT Renderer::Create3DResources()
{
    static_assert(sizeof(MatrixBufferData) == 192);
    D3D11_BUFFER_DESC bufferDesc{};
    bufferDesc.ByteWidth = sizeof(MatrixBufferData);
    bufferDesc.Usage = D3D11_USAGE_DEFAULT;
    bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    HRESULT result = m_Device->CreateBuffer(&bufferDesc, nullptr, m_MatrixBuffer.GetAddressOf());
    if (FAILED(result))
    {
        return result;
    }
    bufferDesc.ByteWidth = sizeof(InstanceOverride);
    const InstanceOverride defaults;
    D3D11_SUBRESOURCE_DATA initialData{};
    initialData.pSysMem = &defaults;
    result = m_Device->CreateBuffer(&bufferDesc, &initialData, m_InstanceOverrideBuffer.GetAddressOf());
    if (FAILED(result))
    {
        return result;
    }
    static_assert(sizeof(FaceSDFBufferData) == 80);
    static_assert(offsetof(FaceSDFBufferData, Options) == 48);
    static_assert(offsetof(FaceSDFBufferData, ShadowOrigin) == 64);
    static_assert(sizeof(AlphaDitherBufferData) == 48);
    static_assert(offsetof(AlphaDitherBufferData, NearFadeEnd) == 16);
    static_assert(offsetof(AlphaDitherBufferData, ScreenWidth) == 32);
    static_assert(offsetof(AlphaDitherBufferData, CameraOpacity) == 44);
    bufferDesc.ByteWidth = sizeof(DirectionalLightSettings);
    result = m_Device->CreateBuffer(&bufferDesc, nullptr, m_LightBuffer.GetAddressOf());
    if (FAILED(result)) return result;

    bufferDesc.ByteWidth = sizeof(ToonSettings);
    result = m_Device->CreateBuffer(&bufferDesc, nullptr, m_ToonBuffer.GetAddressOf());
    if (FAILED(result)) return result;

    bufferDesc.ByteWidth = sizeof(FaceSDFBufferData);
    result = m_Device->CreateBuffer(&bufferDesc, nullptr, m_FaceSDFBuffer.GetAddressOf());
    if (FAILED(result)) return result;

    bufferDesc.ByteWidth = sizeof(AlphaDitherBufferData);
    result = m_Device->CreateBuffer(&bufferDesc, nullptr, m_AlphaDitherBuffer.GetAddressOf());
    if (FAILED(result)) return result;

    static_assert(sizeof(OutlineBufferData) == 48);
    static_assert(offsetof(OutlineBufferData, NearDistance) == 16);
    static_assert(offsetof(OutlineBufferData, NearExpansion) == 24);
    static_assert(offsetof(OutlineBufferData, DrawingEnabled) == 32);
    static_assert(offsetof(OutlineBufferData, FaceScale) == 36);
    static_assert(offsetof(OutlineBufferData, Padding) == 40);
    const OutlineBufferData outlineDefaults;
    bufferDesc.ByteWidth = sizeof(OutlineBufferData);
    initialData.pSysMem = &outlineDefaults;
    result = m_Device->CreateBuffer(&bufferDesc, &initialData, m_OutlineBuffer.GetAddressOf());
    if (FAILED(result)) return result;

    std::string textureError;
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources) return E_FAIL;

    m_DitherTexture = resources->LoadTexture(
        "assets/texture/bayer_matrix.png",
        textureError,
        TextureSamplingMode::Raw);
    if (!m_DitherTexture)
    {
        OutputDebugStringA((textureError + "\n").c_str());
        return E_FAIL;
    }
    for (size_t i = 0; i < m_DepthStates.size(); ++i)
    {
        D3D11_DEPTH_STENCIL_DESC desc{};
        desc.DepthEnable = i != static_cast<size_t>(DepthMode::Disabled);
        desc.DepthWriteMask = (i == static_cast<size_t>(DepthMode::ReadWrite))
                                 ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
        desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        // 深度を書く描画は、深度テストに通った画素へ参照値（地形なら 1、他は 0）を書く。描画順に依らず手前の物の値が残る。
        desc.StencilEnable = i == static_cast<size_t>(DepthMode::ReadWrite);
        desc.StencilReadMask = D3D11_DEFAULT_STENCIL_READ_MASK;
        desc.StencilWriteMask = D3D11_DEFAULT_STENCIL_WRITE_MASK;
        desc.FrontFace = {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP,
                          D3D11_STENCIL_OP_REPLACE, D3D11_COMPARISON_ALWAYS};
        desc.BackFace = desc.FrontFace;
        result = m_Device->CreateDepthStencilState(&desc, m_DepthStates[i].GetAddressOf());
        if (FAILED(result))
        {
            return result;
        }
    }
    for (size_t i = 0; i < m_BlendStates.size(); ++i)
    {
        D3D11_BLEND_DESC desc{};
        D3D11_RENDER_TARGET_BLEND_DESC& target = desc.RenderTarget[0];
        target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        target.BlendEnable = i != static_cast<size_t>(BlendMode::Opaque);
        target.SrcBlend = target.BlendEnable ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_ONE;
        target.DestBlend = D3D11_BLEND_ZERO;
        if (i == static_cast<size_t>(BlendMode::Alpha))
        {
            target.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        }
        else if (i == static_cast<size_t>(BlendMode::IsAdditive))
        {
            target.DestBlend = D3D11_BLEND_ONE;
        }
        target.BlendOp = D3D11_BLEND_OP_ADD;
        target.SrcBlendAlpha = D3D11_BLEND_ONE;
        target.DestBlendAlpha = target.DestBlend;
        target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        result = m_Device->CreateBlendState(&desc, m_BlendStates[i].GetAddressOf());
        if (FAILED(result))
        {
            return result;
        }
    }
    for (size_t i = 0; i < m_CullStates.size(); ++i)
    {
        D3D11_RASTERIZER_DESC desc{};
        desc.FillMode = D3D11_FILL_SOLID;
        desc.CullMode = static_cast<D3D11_CULL_MODE>(i + 1);
        desc.DepthClipEnable = TRUE;
        result = m_Device->CreateRasterizerState(&desc, m_CullStates[i].GetAddressOf());
        if (FAILED(result))
        {
            return result;
        }
    }
    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU = samplerDesc.AddressV = samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    samplerDesc.MaxAnisotropy = 1;
    samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
    result = m_Device->CreateSamplerState(&samplerDesc, m_Sampler.GetAddressOf());
    if (FAILED(result))
    {
        return result;
    }
    samplerDesc.AddressU = samplerDesc.AddressV = samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    result = m_Device->CreateSamplerState(&samplerDesc, m_ClampSampler.GetAddressOf());
    if (FAILED(result)) return result;

    // Debug ビルドの法線表示に使う GPU バッファーと Shader を作る。
#if defined(_DEBUG)
    static_assert(sizeof(NormalDebugBufferData) == 16);
    static_assert(offsetof(NormalDebugBufferData, Padding) == 4);
    const NormalDebugBufferData normalDefaults;
    bufferDesc.ByteWidth = sizeof(NormalDebugBufferData);
    initialData.pSysMem = &normalDefaults;
    result = m_Device->CreateBuffer(&bufferDesc, &initialData, m_NormalDebugBuffer.GetAddressOf());
    if (FAILED(result)) return result;

    m_NormalDebugStaticShader = resources->LoadShader(
        "shader/SU_VS.cso",
        "shader/DebugNormalPS.cso",
        textureError,
        false,
        "shader/DebugNormalGS.cso");
    m_NormalDebugSkinnedShader = resources->LoadShader(
        "shader/SU_SkinningVS.cso",
        "shader/DebugNormalPS.cso",
        textureError,
        true,
        "shader/DebugNormalGS.cso");
    if (!m_NormalDebugStaticShader || !m_NormalDebugSkinnedShader)
    {
        OutputDebugStringA((textureError + "\n").c_str());
        return E_FAIL;
    }
#endif

    SetDirectionalLight(DirectionalLightSettings{});
    SetToonParams(ToonSettings{});
    SetFaceSDF({}, {}, {}, false, {}, false, 0.0f);
    BindAlphaDitherWithoutFarFade();
    SetModelOutline({}, false);
    return S_OK;
}
