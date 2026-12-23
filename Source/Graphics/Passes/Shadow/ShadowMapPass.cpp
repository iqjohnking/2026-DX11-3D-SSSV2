#include "Graphics/Passes/Shadow/ShadowMapPass.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <string>
#include <utility>

#include <d3dcompiler.h>

#include "Camera/Camera.h"

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ShaderSlots.h"


#include "File/AssetPath.h"

#include "Graphics/Settings/LightingSettings.h"

using namespace DirectX::SimpleMath;
using Microsoft::WRL::ComPtr;

namespace
{
    struct ShadowBufferData
    {
        std::array<Matrix, ShadowMapPass::kCascadeCount> LightViewProjection{};
        Vector4 SplitDepths{};
        Vector4 CameraDepthPlane{};
        Vector4 Parameters{};
        Vector4 CascadeParameters{};
    };
    struct NormalBiasBufferData
    {
        Vector3 WorldTexelSizes{};
        float OffsetScale = 0.0f;
    };
    static_assert(sizeof(ShadowBufferData) == 256);
    static_assert(offsetof(ShadowBufferData, SplitDepths) == 192);
    static_assert(offsetof(ShadowBufferData, CascadeParameters) == 240);
    static_assert(sizeof(NormalBiasBufferData) == 16);
    static_assert(offsetof(NormalBiasBufferData, OffsetScale) == 12);
    static_assert(ShadowMapPass::kCascadeCount == 3);

    unsigned int Resolution(ShadowQuality quality)
    {
        switch (quality)
        {
        case ShadowQuality::Performance: return 1024;
        case ShadowQuality::Standard: return 2048;
        default: return 4096;
        }
    }
}
namespace
{
    // 有限でない値は許容範囲の下限に置き換えてから範囲内に収める。
    float ClampFinite(float value, float minimum, float maximum)
    {
        return std::clamp(std::isfinite(value) ? value : minimum, minimum, maximum);
    }
}

// ===== 準備 =====

HRESULT ShadowMapPass::Initialize(Renderer& renderer)
{
    Shutdown();
    m_Settings = ShadowSettings{};
    ID3D11Device* device = renderer.GetDevice();
    if (!device) return E_UNEXPECTED;

    std::string path, error;
    if (!AssetPath::Resolve("shader/ShadowDepthPS.cso", path, error)) return E_FAIL;

    const std::filesystem::path shaderPath(std::u8string(path.begin(), path.end()));
    ComPtr<ID3DBlob> code;
    HRESULT result = D3DReadFileToBlob(shaderPath.c_str(), code.GetAddressOf());
    if (FAILED(result)) return result;

    result = device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, m_DepthShader.GetAddressOf());
    if (FAILED(result)) return result;

    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof(ShadowBufferData);
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    result = device->CreateBuffer(&buffer, nullptr, m_ShadowBuffer.GetAddressOf());
    if (FAILED(result)) return result;

    buffer.ByteWidth = sizeof(NormalBiasBufferData);
    result = device->CreateBuffer(&buffer, nullptr, m_NormalBiasBuffer.GetAddressOf());
    if (FAILED(result)) return result;

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    result = device->CreateSamplerState(&sampler, m_Sampler.GetAddressOf());
    if (FAILED(result)) return result;

    result = CreateMaps(device, GetResolution());
    if (SUCCEEDED(result))
    {
        BindForLighting(renderer);
    }
    return result;
}

bool ShadowMapPass::SetSettings(Renderer& renderer, const ShadowSettings& settings)
{
    const ShadowSettings next = SanitizeSettings(settings);
    if (!EnsureResolution(renderer, ResolveQuality(next, m_PlayerQuality))) return false;

    m_Settings = next;
    return true;
}

bool ShadowMapPass::SetPlayerQuality(Renderer& renderer, int quality)
{
    if (quality < kPlayerQualityAuthored || quality > static_cast<int>(ShadowQuality::High) + 1) return false;

    if (!EnsureResolution(renderer, ResolveQuality(m_Settings, quality))) return false;

    m_PlayerQuality = quality;
    return true;
}

// ===== 毎フレーム =====

void ShadowMapPass::Render(
    Renderer& renderer,
    const Camera& camera,
    const DirectionalLightSettings& light,
    float daylight,
    const std::function<void()>& drawShadowCasters)
{
    m_IsReady = false;
    ID3D11DeviceContext* context = renderer.GetContext();
    if (daylight <= 0.0f || !GetEffectiveSettings().IsEnabled || !context || !m_View || !m_DepthShader) return;

    const float aspect = static_cast<float>(renderer.GetWidth()) / static_cast<float>(std::max(renderer.GetHeight(), 1u));
    m_Cascades = BuildCascades(camera, {light.Direction.x, light.Direction.y, light.Direction.z}, aspect);
    ComPtr<ID3D11RenderTargetView> previousTarget;
    ComPtr<ID3D11DepthStencilView> previousDepth;
    ComPtr<ID3D11DepthStencilState> previousDepthState;
    ComPtr<ID3D11BlendState> previousBlend;
    ComPtr<ID3D11RasterizerState> previousCull;
    UINT stencil = 0, sampleMask = 0;
    float blendFactor[4]{};
    D3D11_VIEWPORT previousViewport{};
    UINT viewportCount = 1;
    context->OMGetRenderTargets(1, previousTarget.GetAddressOf(), previousDepth.GetAddressOf());
    context->OMGetDepthStencilState(previousDepthState.GetAddressOf(), &stencil);
    context->OMGetBlendState(previousBlend.GetAddressOf(), blendFactor, &sampleMask);
    context->RSGetState(previousCull.GetAddressOf());
    context->RSGetViewports(&viewportCount, &previousViewport);
    // 同じ貼図を出力と入力へ同時に設定しない。
    ID3D11ShaderResourceView* noView = nullptr;
    context->PSSetShaderResources(ShaderSlots::kShadowMap, 1, &noView);
    const D3D11_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(GetResolution()), static_cast<float>(GetResolution()), 0.0f, 1.0f};
    context->RSSetViewports(1, &viewport);
    context->PSSetShader(m_DepthShader.Get(), nullptr, 0);
    context->GSSetShader(nullptr, nullptr, 0);
    renderer.SetDepthMode(Renderer::DepthMode::ReadWrite);
    renderer.SetBlendMode(Renderer::BlendMode::Opaque);
    constexpr float clear[] = {1.0f, 1.0f, 1.0f, 1.0f};
    for (unsigned int i = 0; i < kCascadeCount; ++i)
    {
        ID3D11RenderTargetView* target = m_Targets[i].Get();
        context->ClearRenderTargetView(target, clear);
        context->ClearDepthStencilView(m_Depth.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
        context->OMSetRenderTargets(1, &target, m_Depth.Get());
        renderer.SetViewProjection(m_Cascades.Views[i], m_Cascades.Projections[i]);
        drawShadowCasters();
    }
    ID3D11RenderTargetView* target = previousTarget.Get();
    context->OMSetRenderTargets(1, &target, previousDepth.Get());
    if (viewportCount)
    {
        context->RSSetViewports(viewportCount, &previousViewport);
    }
    context->OMSetDepthStencilState(previousDepthState.Get(), stencil);
    context->OMSetBlendState(previousBlend.Get(), blendFactor, sampleMask);
    context->RSSetState(previousCull.Get());
    renderer.SetCamera(camera);
    m_IsReady = true;
}

// ===== 終了 =====

void ShadowMapPass::Shutdown()
{
    m_PlayerQuality = kPlayerQualityAuthored;
    m_IsReady = false;
    m_Cascades = {};
    m_View.Reset();
    for (Microsoft::WRL::ComPtr<ID3D11RenderTargetView>& target : m_Targets)
    {
        target.Reset();
    }
    m_Texture.Reset();
    m_Depth.Reset();
    m_Sampler.Reset();
    m_DepthShader.Reset();
    m_ShadowBuffer.Reset();
    m_NormalBiasBuffer.Reset();
}

// ===== 細部 =====

ShadowSettings ShadowMapPass::SanitizeSettings(ShadowSettings settings)
{
    // 有限でない値は許容範囲の下限に置き換える。
    if (settings.Quality != ShadowQuality::Performance && settings.Quality != ShadowQuality::Standard &&
        settings.Quality != ShadowQuality::High)
    {
        settings.Quality = ShadowQuality::Performance;
    }
    settings.DepthBias = ClampFinite(settings.DepthBias, 0.0f, 0.01f);
    settings.Strength = ClampFinite(settings.Strength, 0.0f, 1.0f);
    settings.NormalOffsetScale = ClampFinite(settings.NormalOffsetScale, 0.0f, 10.0f);
    settings.ForcedShadowNdotLThreshold = ClampFinite(settings.ForcedShadowNdotLThreshold, -1.0f, 1.0f);
    settings.PcfRadius = std::clamp(settings.PcfRadius, 0, 3);
    settings.MaxDistance = ClampFinite(settings.MaxDistance, 1.0f, 500.0f);
    settings.FirstSplitFraction = ClampFinite(settings.FirstSplitFraction, 0.001f, 0.998f);
    settings.SecondSplitFraction = ClampFinite(settings.SecondSplitFraction, settings.FirstSplitFraction + 0.001f, 0.999f);
    settings.CascadeBlendFraction = ClampFinite(settings.CascadeBlendFraction, 0.0f, 0.5f);
    settings.CasterMargin = ClampFinite(settings.CasterMargin, 1.0f, 200.0f);
    return settings;
}

unsigned int ShadowMapPass::GetResolution() const
{
    return Resolution(GetEffectiveSettings().Quality);
}

void ShadowMapPass::BindForLighting(Renderer& renderer, float daylight) const
{
    ID3D11DeviceContext* context = renderer.GetContext();
    if (!context || !m_ShadowBuffer || !m_NormalBiasBuffer) return;

    ShadowBufferData data;
    for (unsigned int i = 0; i < kCascadeCount; ++i)
    {
        data.LightViewProjection[i] = m_Cascades.Views[i] * m_Cascades.Projections[i];
    }
    // V2 の HLSL は row_major。V1 と異なり転置しない。
    data.SplitDepths = m_Cascades.SplitDepths;
    data.CameraDepthPlane = m_Cascades.CameraDepthPlane;
    data.Parameters = {1.0f / GetResolution(), 1.0f / GetResolution(), m_Settings.DepthBias,
                       (m_IsReady && GetEffectiveSettings().IsEnabled) ? m_Settings.Strength * daylight : 0.0f};
    data.CascadeParameters = {m_Cascades.NearDepth, static_cast<float>(m_Settings.PcfRadius), m_Settings.ForcedShadowNdotLThreshold, 0.0f};
    const NormalBiasBufferData normal{{m_Cascades.WorldTexelSizes[0], m_Cascades.WorldTexelSizes[1], m_Cascades.WorldTexelSizes[2]}, m_Settings.NormalOffsetScale};
    context->UpdateSubresource(m_ShadowBuffer.Get(), 0, nullptr, &data, 0, 0);
    context->UpdateSubresource(m_NormalBiasBuffer.Get(), 0, nullptr, &normal, 0, 0);
    ID3D11Buffer* buffer = m_ShadowBuffer.Get();
    context->PSSetConstantBuffers(ShaderSlots::kShadow, 1, &buffer);
    buffer = m_NormalBiasBuffer.Get();
    context->PSSetConstantBuffers(ShaderSlots::kShadowNormalBias, 1, &buffer);
    ID3D11ShaderResourceView* view = m_View.Get();
    context->PSSetShaderResources(ShaderSlots::kShadowMap, 1, &view);
    ID3D11SamplerState* sampler = m_Sampler.Get();
    context->PSSetSamplers(ShaderSlots::kShadowSampler, 1, &sampler);
}

ShadowSettings ShadowMapPass::GetEffectiveSettings() const
{
    ShadowSettings settings = m_Settings;
    if (m_PlayerQuality != kPlayerQualityAuthored)
    {
        settings.IsEnabled = m_PlayerQuality != kPlayerQualityOff;
        settings.Quality = ResolveQuality(m_Settings, m_PlayerQuality);
    }
    return settings;
}

int ShadowMapPass::ToPlayerQuality(const ShadowSettings& settings)
{
    if (settings.IsEnabled)
    {
        return static_cast<int>(settings.Quality) + 1;
    }
    return kPlayerQualityOff;
}

HRESULT ShadowMapPass::CreateMaps(ID3D11Device* device, unsigned int resolution)
{
    if (!device) return E_UNEXPECTED;

    // 全資源の作成が成功してから交換し、品質変更の失敗で以前の影を失わない。
    ComPtr<ID3D11Texture2D> texture, depthTexture;
    ComPtr<ID3D11ShaderResourceView> view;
    ComPtr<ID3D11DepthStencilView> depth;
    std::array<ComPtr<ID3D11RenderTargetView>, kCascadeCount> targets;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = resolution;
    desc.MipLevels = 1;
    desc.ArraySize = kCascadeCount;
    desc.Format = DXGI_FORMAT_R32_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    HRESULT result = device->CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
    if (FAILED(result)) return result;

    for (unsigned int i = 0; i < kCascadeCount; ++i)
    {
        D3D11_RENDER_TARGET_VIEW_DESC targetDesc{};
        targetDesc.Format = desc.Format;
        targetDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
        targetDesc.Texture2DArray.FirstArraySlice = i;
        targetDesc.Texture2DArray.ArraySize = 1;
        result = device->CreateRenderTargetView(texture.Get(), &targetDesc, targets[i].GetAddressOf());
        if (FAILED(result)) return result;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc{};
    viewDesc.Format = desc.Format;
    viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
    viewDesc.Texture2DArray.MipLevels = 1;
    viewDesc.Texture2DArray.ArraySize = kCascadeCount;
    result = device->CreateShaderResourceView(texture.Get(), &viewDesc, view.GetAddressOf());
    if (FAILED(result)) return result;

    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    result = device->CreateTexture2D(&desc, nullptr, depthTexture.GetAddressOf());
    if (FAILED(result)) return result;

    result = device->CreateDepthStencilView(depthTexture.Get(), nullptr, depth.GetAddressOf());
    if (FAILED(result)) return result;

    m_Texture = std::move(texture);
    m_Targets = std::move(targets);
    m_View = std::move(view);
    m_Depth = std::move(depth);
    return S_OK;
}

ShadowMapPass::CascadeData ShadowMapPass::BuildCascades(const Camera& camera, const Vector3& lightDirection, float aspectRatio) const
{
    const ShadowSettings& settings = m_Settings;

    CascadeData cascades{};
    cascades.NearDepth = std::max(camera.GetNearPlane(), 0.01f);
    const float farDepth = std::max(cascades.NearDepth + 0.01f, std::min(camera.GetFarPlane(), settings.MaxDistance));
    const float range = farDepth - cascades.NearDepth;
    cascades.SplitDepths =
        Vector4(
            cascades.NearDepth + range * settings.FirstSplitFraction,
            cascades.NearDepth + range * settings.SecondSplitFraction,
            farDepth,
            settings.CascadeBlendFraction);
    const std::array<float, kCascadeCount> splits{cascades.SplitDepths.x, cascades.SplitDepths.y,
                                                 cascades.SplitDepths.z};

    const Matrix inverseView = camera.GetViewMatrix().Invert();
    const Matrix cameraProjection = camera.GetProjectionMatrix(aspectRatio);
    Vector3 cameraForward = Vector3::TransformNormal(Vector3(0.0f, 0.0f, 1.0f), inverseView);
    cameraForward.Normalize();
    cascades.CameraDepthPlane =
        Vector4(cameraForward.x, cameraForward.y, cameraForward.z, -cameraForward.Dot(camera.GetPosition()));

    Vector3 direction = lightDirection;
    if (direction.LengthSquared() < 1.0e-6f)
    {
        direction = Vector3(0.0f, -1.0f, 0.0f);
    }
    direction.Normalize();
    const Vector3 lightUp = (std::abs(direction.Dot(Vector3::Up)) > 0.95f) ? Vector3::Right : Vector3::Up;
    const Matrix lightRotation = DirectX::XMMatrixLookAtLH(Vector3::Zero, direction, lightUp);
    const Matrix inverseLightRotation = lightRotation.Invert();
    const float resolution = static_cast<float>(GetResolution());

    for (UINT cascade = 0; cascade < kCascadeCount; ++cascade)
    {
        float nearDepth = cascades.NearDepth;
        if (cascade > 0)
        {
            const float previousNear = (cascade > 1) ? splits[cascade - 2] : cascades.NearDepth;
            // 前段との混合区間を次段の投影範囲にも含める。
            nearDepth = splits[cascade - 1] - (splits[cascade - 1] - previousNear) * settings.CascadeBlendFraction;
        }
        const float endDepth = splits[cascade];
        const float halfDepth = (endDepth - nearDepth) * 0.5f;
        const float halfWidth = endDepth / cameraProjection._11;
        const float halfHeight = endDepth / cameraProjection._22;
        // 回転しても範囲が変わらない球で包み、半径を固定刻みに丸める。
        float radius =
            std::ceil(std::sqrt(halfWidth * halfWidth + halfHeight * halfHeight + halfDepth * halfDepth) * 16.0f) /
            16.0f;
        // PCF と線形比較が境界で不足しないよう余白を追加する。
        radius *= resolution / (resolution - 2.0f * (settings.PcfRadius + 1));
        const Vector3 center = Vector3::Transform(Vector3(0.0f, 0.0f, (nearDepth + endDepth) * 0.5f), inverseView);
        Vector3 lightCenter = Vector3::Transform(center, lightRotation);
        const float worldTexelSize = 2.0f * radius / resolution;
        cascades.WorldTexelSizes[cascade] = worldTexelSize;
        // 光空間の中心を貼図のテクセルへ揃え、移動時のちらつきを抑える。
        lightCenter.x = std::round(lightCenter.x / worldTexelSize) * worldTexelSize;
        lightCenter.y = std::round(lightCenter.y / worldTexelSize) * worldTexelSize;
        const Vector3 snappedCenter = Vector3::Transform(lightCenter, inverseLightRotation);
        const Vector3 lightPosition = snappedCenter - direction * (radius + settings.CasterMargin);
        cascades.Views[cascade] = DirectX::XMMatrixLookAtLH(lightPosition, snappedCenter, lightUp);
        cascades.Projections[cascade] = DirectX::XMMatrixOrthographicLH(
            2.0f * radius,
            2.0f * radius,
            0.1f,
            2.0f * (radius + settings.CasterMargin));
    }
    return cascades;
}

ShadowQuality ShadowMapPass::ResolveQuality(const ShadowSettings& authored, int playerQuality)
{
    if (playerQuality > kPlayerQualityOff)
    {
        return static_cast<ShadowQuality>(playerQuality - 1);
    }
    return authored.Quality;
}

// 現在の影マップと解像度が違うときだけ作り直す。失敗時は既存の資源を残す。
bool ShadowMapPass::EnsureResolution(Renderer& renderer, ShadowQuality quality)
{
    if (!m_Texture || Resolution(quality) == GetResolution()) return true;

    if (FAILED(CreateMaps(renderer.GetDevice(), Resolution(quality)))) return false;

    m_IsReady = false;
    return true;
}
