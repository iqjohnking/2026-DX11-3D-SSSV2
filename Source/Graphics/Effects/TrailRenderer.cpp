#include "Graphics/Effects/TrailRenderer.h"

#include <cstring>
#include <limits>
#include <utility>
#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/ShaderSlots.h"
#include "Graphics/Material/Texture.h"

using namespace DirectX::SimpleMath;

bool TrailRenderer::Initialize(std::size_t capacity, const std::shared_ptr<const Shader>& shader, std::string& error)
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer || !shader || capacity == 0)
    {
        error = "Renderer, trail shader and vertex capacity must be ready.";
        return false;
    }
    ID3D11Device* device = renderer->GetDevice();
    if (!device)
    {
        error = "Renderer must be ready to create the trail.";
        return false;
    }
    if (capacity > std::numeric_limits<UINT>::max() / sizeof(Vertex3D))
    {
        error = "Sword trail maxPoints and subdivisions are too large for one vertex buffer.";
        return false;
    }
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(sizeof(Vertex3D) * capacity);
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
    if (FAILED(device->CreateBuffer(&desc, nullptr, buffer.GetAddressOf())))
    {
        error = "Failed to create sword trail vertex buffer.";
        return false;
    }
    m_Shader = shader;
    m_VertexBuffer = std::move(buffer);
    m_VertexCapacity = capacity;
    return true;
}

void TrailRenderer::Draw(std::span<const Vertex3D> vertices, std::span<const TrailDrawRange> ranges, const DirectX::SimpleMath::Matrix& world)
{
    if (vertices.empty() || ranges.empty() || !m_Shader || !m_VertexBuffer || vertices.size() > m_VertexCapacity) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context) return;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(m_VertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;

    std::memcpy(mapped.pData, vertices.data(), vertices.size_bytes());
    context->Unmap(m_VertexBuffer.Get(), 0);

    // 深度は読み取り専用。呼び出し元の描画状態を保存して戻す。
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler;
    FLOAT factors[4]{};
    UINT mask = 0, stencil = 0;
    context->OMGetBlendState(blend.GetAddressOf(), factors, &mask);
    context->OMGetDepthStencilState(depth.GetAddressOf(), &stencil);
    context->RSGetState(raster.GetAddressOf());
    context->PSGetSamplers(ShaderSlots::DefaultSampler, 1, sampler.GetAddressOf());
    renderer->SetCullMode(D3D11_CULL_NONE);
    renderer->SetDepthMode(Renderer::DepthMode::ReadOnly);
    renderer->SetTextureAddressMode(Renderer::TextureAddressMode::Clamp);
    renderer->SetWorldMatrix(world);
    m_Shader->SetGpu();
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11Buffer* buffer = m_VertexBuffer.Get();
    constexpr UINT kStride = sizeof(Vertex3D), kOffset = 0;
    context->IASetVertexBuffers(0, 1, &buffer, &kStride, &kOffset);
    for (const TrailDrawRange& range : ranges)
    {
        const Texture* texture = range.Image;
        if (!texture || range.Count == 0 || range.Start > vertices.size() || range.Count > vertices.size() - range.Start) continue;

        renderer->SetBlendMode(range.IsAdditive ? Renderer::BlendMode::IsAdditive : Renderer::BlendMode::Alpha);
        texture->SetGpu(ShaderSlots::DiffuseTexture);
        renderer->Draw(static_cast<UINT>(range.Count), static_cast<UINT>(range.Start));
    }
    context->OMSetBlendState(blend.Get(), factors, mask);
    context->OMSetDepthStencilState(depth.Get(), stencil);
    context->RSSetState(raster.Get());
    ID3D11SamplerState* restoredSampler = sampler.Get();
    context->PSSetSamplers(ShaderSlots::DefaultSampler, 1, &restoredSampler);
}
