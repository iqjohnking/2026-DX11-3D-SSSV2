#include "Graphics/Model/MeshRenderer.h"

#include <cstring>
#include <limits>
#include <utility>

#include "Graphics/Device/Renderer.h"

// ===== 準備 =====

bool MeshRenderer::Create(
    const std::vector<Vertex3D>& vertices,
    const std::vector<unsigned int>& indices,
    std::string& error)
{
    return CreateBuffers(vertices.data(), vertices.size(), sizeof(Vertex3D), indices, error);
}

bool MeshRenderer::Create(
    const std::vector<SkinnedVertex3D>& vertices,
    const std::vector<unsigned int>& indices,
    std::string& error)
{
    return CreateBuffers(vertices.data(), vertices.size(), sizeof(SkinnedVertex3D), indices, error);
}

bool MeshRenderer::CreateDynamic(
    const std::vector<SkinnedVertex3D>& vertices,
    const std::vector<unsigned int>& indices,
    std::string& error)
{
    return CreateBuffers(vertices.data(), vertices.size(), sizeof(SkinnedVertex3D), indices, error, true);
}

// ===== 毎フレーム =====

bool MeshRenderer::UpdateVertices(const std::vector<SkinnedVertex3D>& vertices)
{
    ID3D11DeviceContext* context = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        context = renderer->GetContext();
    }
    if (!context || !IsValid() || !m_IsDynamic || m_VertexStride != sizeof(SkinnedVertex3D) ||
        vertices.size() != m_VertexCount)
    {
        return false;
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(m_VertexBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
    {
        return false;
    }
    std::memcpy(mapped.pData, vertices.data(), vertices.size() * sizeof(SkinnedVertex3D));
    context->Unmap(m_VertexBuffer.Get(), 0);
    return true;
}

void MeshRenderer::Draw() const
{
    DrawGeometry();
#if defined(_DEBUG)
    if (IsValid())
    {
        if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
        {
            renderer->DrawVertexNormals(m_VertexCount, m_VertexStride == sizeof(SkinnedVertex3D));
        }
    }
#endif
}

void MeshRenderer::DrawGeometry() const
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context || !IsValid())
    {
        return;
    }
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11Buffer* vertices = m_VertexBuffer.Get();
    const UINT stride = m_VertexStride, offset = 0;
    context->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
    context->IASetIndexBuffer(m_IndexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
    renderer->DrawIndexed(m_IndexCount);
}

// ===== 細部 =====

bool MeshRenderer::CreateBuffers(
    const void* vertices,
    std::size_t vertexCount,
    UINT stride,
    const std::vector<unsigned int>& indices,
    std::string& error,
    bool isDynamic)
{
    error.clear();
    ID3D11Device* device = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        device = renderer->GetDevice();
    }
    if (!device)
    {
        error = "Renderer is not ready";
        return false;
    }
    if (!vertices || vertexCount == 0 || indices.empty() || indices.size() % 3 != 0 ||
        vertexCount > (std::numeric_limits<UINT>::max)() / stride ||
        indices.size() > (std::numeric_limits<UINT>::max)() / sizeof(unsigned int))
    {
        error = "Mesh data is invalid or too large";
        return false;
    }
    for (const unsigned int index : indices)
    {
        if (index >= vertexCount)
        {
            error = "Mesh vertex index is out of range";
            return false;
        }
    }

    // 両方のバッファが完成するまで、以前のメッシュを置き換えない。
    MeshRenderer next;
    D3D11_BUFFER_DESC desc{};
    desc.Usage = (isDynamic) ? D3D11_USAGE_DYNAMIC : D3D11_USAGE_IMMUTABLE;
    desc.CPUAccessFlags = (isDynamic) ? D3D11_CPU_ACCESS_WRITE : 0;
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.ByteWidth = static_cast<UINT>(vertexCount * stride);
    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = vertices;
    if (FAILED(device->CreateBuffer(&desc, &data, next.m_VertexBuffer.GetAddressOf())))
    {
        error = "Failed to create vertex buffer";
        return false;
    }
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.CPUAccessFlags = 0;
    desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
    desc.ByteWidth = static_cast<UINT>(indices.size() * sizeof(unsigned int));
    data.pSysMem = indices.data();
    if (FAILED(device->CreateBuffer(&desc, &data, next.m_IndexBuffer.GetAddressOf())))
    {
        error = "Failed to create index buffer";
        return false;
    }
    next.m_IndexCount = static_cast<UINT>(indices.size());
    next.m_VertexCount = static_cast<UINT>(vertexCount);
    next.m_VertexStride = stride;
    next.m_IsDynamic = isDynamic;
    *this = std::move(next);
    return true;
}
