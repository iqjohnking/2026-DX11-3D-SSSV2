#include "Graphics/Passes/FootprintMap.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ShaderSlots.h"

using namespace DirectX::SimpleMath;

namespace
{
    // FootprintUpdatePS.hlsl の FootprintUpdate と同じ並び。
    struct UpdateBuffer
    {
        int OffsetX;
        int OffsetZ;
        float Decay;
        unsigned int StampCount;
        Vector2 Origin;
        float TexelSize;
        float Padding;
        Vector4 Stamps[32];
    };
    static_assert(sizeof(UpdateBuffer) == 544);
    static_assert(offsetof(UpdateBuffer, Stamps) == 32);

    // SU_Toon_AlphaDitherPS.hlsl の FootprintBuffer と同じ並び。
    struct TerrainBuffer
    {
        Vector2 Origin;
        float TexelSize;
        float WindowSize;
        float Depth;
        float RimHeight;
        float Darken;
#if defined(_DEBUG)
        float DebugCoverage;
#else
        float Padding;
#endif
    };
    static_assert(sizeof(TerrainBuffer) == 32);

    // 一度に薄める割合。1 に近い値を毎フレーム掛けると、半精度の丸めで薄れる速さがフレームレートごとに変わる。
    constexpr float kFadeStepRatio = 0.98f;
}

// ===== 毎フレーム =====

HRESULT FootprintMap::Update(Renderer& renderer, const Vector3& center)
{
    if (!m_Settings.IsEnabled) return S_OK;

    ID3D11DeviceContext* context = renderer.GetContext();
    if (!context) return E_UNEXPECTED;

    HRESULT result = EnsureResources(renderer);
    if (FAILED(result)) return result;

    if (m_IsClearPending)
    {
        constexpr float kZero[4] = {};
        for (const auto& target : m_Targets)
        {
            context->ClearRenderTargetView(target.Get(), kZero);
        }
        m_IsClearPending = false;
    }

    // 中心は画素の格子にそろえ、ずらしても足跡がにじまないようにする。
    const float texel = m_Settings.WindowSize / static_cast<float>(kResolution);
    const int centerX = static_cast<int>(std::lround(center.x / texel));
    const int centerZ = static_cast<int>(std::lround(center.z / texel));
    UpdateBuffer data{};
    data.OffsetX = m_HasCenter ? centerX - m_CenterX : 0;
    data.OffsetZ = m_HasCenter ? centerZ - m_CenterZ : 0;
    m_CenterX = centerX;
    m_CenterZ = centerZ;
    m_HasCenter = true;
    // 丸めの影響を受けない幅になるまで時間を溜め、まとめて薄める。それまでは濃さを変えない。
    const float decay = std::pow(0.02f, m_PendingSeconds / m_Settings.FadeSeconds);
    data.Decay = 1.0f;
    if (decay <= kFadeStepRatio)
    {
        data.Decay = decay;
        m_PendingSeconds = 0.0f;
    }
    data.Origin = Vector2(static_cast<float>(centerX - kResolution / 2), static_cast<float>(centerZ - kResolution / 2)) * texel;
    data.TexelSize = texel;
    const std::size_t count = std::min<std::size_t>(m_Stamps.size(), kMaxStampsPerUpdate);
    data.StampCount = static_cast<unsigned int>(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        data.Stamps[i] = Vector4(m_Stamps[i].Position.x, m_Stamps[i].Position.y, m_Stamps[i].Radius, m_Stamps[i].Strength);
    }
    m_Stamps.erase(m_Stamps.begin(), m_Stamps.begin() + static_cast<std::ptrdiff_t>(count));

    // 全画面パスは描画先と表示範囲を変えるので、呼ぶ前の状態へ戻す。
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> previousTarget;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> previousDepth;
    context->OMGetRenderTargets(1, previousTarget.GetAddressOf(), previousDepth.GetAddressOf());
    UINT viewportCount = 1;
    D3D11_VIEWPORT previousViewport{};
    context->RSGetViewports(&viewportCount, &previousViewport);
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> previousRasterizer;
    context->RSGetState(previousRasterizer.GetAddressOf());

    const int next = 1 - m_Current;
    result = m_Pass.Execute(renderer, m_Views[m_Current].Get(), m_Targets[next].Get(), kResolution, kResolution, &data);

    ID3D11RenderTargetView* target = previousTarget.Get();
    context->OMSetRenderTargets(1, &target, previousDepth.Get());
    if (viewportCount > 0) context->RSSetViewports(1, &previousViewport);
    context->RSSetState(previousRasterizer.Get());
    if (FAILED(result)) return result;

    m_Current = next;
    TerrainBuffer terrain{data.Origin, texel, m_Settings.WindowSize, m_Settings.Depth, m_Settings.RimHeight, m_Settings.Darken, 0.0f};
#if defined(_DEBUG)
    ++m_DebugUpdateCount;
    terrain.DebugCoverage = m_IsDebugCoverageVisible ? 1.0f : 0.0f;
#endif
    context->UpdateSubresource(m_TerrainBuffer.Get(), 0, nullptr, &terrain, 0, 0);
    return S_OK;
}

// ===== 終了 =====

void FootprintMap::Clear()
{
    m_Stamps.clear();
    m_PendingSeconds = 0.0f;
    m_IsClearPending = true;
    m_HasCenter = false;
#if defined(_DEBUG)
    m_DebugUpdateCount = 0;
#endif
}

// ===== 細部 =====

HRESULT FootprintMap::EnsureResources(Renderer& renderer)
{
    if (m_IsReady) return S_OK;

    ID3D11Device* device = renderer.GetDevice();
    if (!device) return E_UNEXPECTED;

    HRESULT result = m_Pass.Initialize(renderer, "shader/FootprintUpdatePS.cso", sizeof(UpdateBuffer));
    if (FAILED(result)) return result;

    // 8 bit では毎フレームの減衰が丸めで止まるため、半精度にする。
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = kResolution;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R16G16_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    for (std::size_t i = 0; i < m_Targets.size(); ++i)
    {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        result = device->CreateTexture2D(&desc, nullptr, texture.GetAddressOf());
        if (SUCCEEDED(result)) result = device->CreateRenderTargetView(texture.Get(), nullptr, m_Targets[i].GetAddressOf());
        if (SUCCEEDED(result)) result = device->CreateShaderResourceView(texture.Get(), nullptr, m_Views[i].GetAddressOf());
        if (FAILED(result)) return result;
    }
    D3D11_BUFFER_DESC bufferDesc{};
    bufferDesc.ByteWidth = sizeof(TerrainBuffer);
    bufferDesc.Usage = D3D11_USAGE_DEFAULT;
    bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    result = device->CreateBuffer(&bufferDesc, nullptr, m_TerrainBuffer.GetAddressOf());
    if (FAILED(result)) return result;

    m_IsReady = true;
    return S_OK;
}

void FootprintMap::Bind(Renderer& renderer, bool isDrawingEnabled) const
{
    ID3D11DeviceContext* context = renderer.GetContext();
    if (!context) return;

    const bool isBound = isDrawingEnabled && m_IsReady && m_Settings.IsEnabled;
    ID3D11ShaderResourceView* view = isBound ? m_Views[m_Current].Get() : nullptr;
    context->PSSetShaderResources(ShaderSlots::kFootprintMap, 1, &view);
    bool isBufferBound = isBound;
#if defined(_DEBUG)
    isBufferBound |= m_IsDebugCoverageVisible && m_IsReady && m_Settings.IsEnabled;
#endif
    ID3D11Buffer* buffer = isBufferBound ? m_TerrainBuffer.Get() : nullptr;
    context->PSSetConstantBuffers(ShaderSlots::kFootprint, 1, &buffer);
}
