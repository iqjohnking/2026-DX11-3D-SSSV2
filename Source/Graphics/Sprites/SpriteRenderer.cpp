#include "Graphics/Sprites/SpriteRenderer.h"

#include <cstring>
#include <utility>
#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/ShaderSlots.h"
#include "Graphics/Material/Texture.h"

bool SpriteRenderer::Initialize(const std::shared_ptr<const Shader>& shader, std::string& error)
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer || !shader)
    {
        error = "Renderer and sprite shader must be ready.";
        return false;
    }
    ID3D11Device* device = renderer->GetDevice();
    if (!device)
    {
        error = "Renderer must be ready.";
        return false;
    }
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof(Vertex3D) * 4;
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    Microsoft::WRL::ComPtr<ID3D11Buffer> vertices;
    if (FAILED(device->CreateBuffer(&desc, nullptr, vertices.GetAddressOf())))
    {
        error = "Failed to create sprite vertex buffer.";
        return false;
    }
    // 全て作成できてから置き換え、再初期化失敗時は以前の資源を残す。
    m_Shader = shader;
    m_VertexBuffer = std::move(vertices);
    return true;
}

void SpriteRenderer::Draw(const Texture& texture, const std::array<Vertex3D, 4>& vertices,
    const DirectX::SimpleMath::Matrix& world)
{
    if (!m_Shader || !m_VertexBuffer || !texture.IsLoaded()) return;

    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context) return;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(m_VertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
    {
        return;
    }
    std::memcpy(mapped.pData, vertices.data(), sizeof(vertices));
    context->Unmap(m_VertexBuffer.Get(), 0);
    renderer->SetWorldMatrix(world);
    m_Shader->SetGpu();
    texture.SetGpu(ShaderSlots::DiffuseTexture);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11Buffer* buffer = m_VertexBuffer.Get();
    constexpr UINT kStride = sizeof(Vertex3D), kOffset = 0;
    context->IASetVertexBuffers(0, 1, &buffer, &kStride, &kOffset);
    // 四頂点を直接描画するため、インデックスバッファは不要。
    renderer->Draw(4);
}
