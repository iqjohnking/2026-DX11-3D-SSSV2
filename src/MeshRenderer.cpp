#include "MeshRenderer.h"

#include <limits>
#include <utility>

#include "Renderer.h"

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

bool MeshRenderer::CreateBuffers(
    const void* vertices,
    std::size_t vertexCount,
    UINT stride,
    const std::vector<unsigned int>& indices,
    std::string& error)
{
    error.clear();
    ID3D11Device* device = Renderer::GetInstance()->GetDevice();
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
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.ByteWidth = static_cast<UINT>(vertexCount * stride);
    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = vertices;
    if (FAILED(device->CreateBuffer(&desc, &data, next.m_VertexBuffer.GetAddressOf())))
    {
        error = "Failed to create vertex buffer";
        return false;
    }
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
    *this = std::move(next);
    return true;
}

void MeshRenderer::Draw() const
{
    DrawGeometry();
#if defined(_DEBUG)
    if (IsValid())
        Renderer::GetInstance()->DrawVertexNormals(m_VertexCount, m_VertexStride == sizeof(SkinnedVertex3D));
#endif
}

void MeshRenderer::DrawGeometry() const
{
    ID3D11DeviceContext* context = Renderer::GetInstance()->GetContext();
    if (!context || !IsValid())
        return;
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11Buffer* vertices = m_VertexBuffer.Get();
    const UINT stride = m_VertexStride, offset = 0;
    context->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
    context->IASetIndexBuffer(m_IndexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
    context->DrawIndexed(m_IndexCount, 0, 0);
}
