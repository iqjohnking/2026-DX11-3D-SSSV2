#include "MeshRenderer.h"

#include <limits>
#include <utility>

#include "Renderer.h"

bool MeshRenderer::Create(const std::vector<Vertex3D>& vertices,
    const std::vector<unsigned int>& indices, std::string& error)
{
    error.clear();
    ID3D11Device* device = Renderer::GetInstance()->GetDevice();
    if (!device)
    {
        error = "Renderer is not ready";
        return false;
    }
    if (vertices.empty() || indices.empty() || indices.size() % 3 != 0 ||
        vertices.size() > (std::numeric_limits<UINT>::max)() / sizeof(Vertex3D) ||
        indices.size() > (std::numeric_limits<UINT>::max)() / sizeof(unsigned int))
    {
        error = "Mesh data is invalid or too large";
        return false;
    }
    for (const auto index : indices)
    {
        if (index >= vertices.size())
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
    desc.ByteWidth = static_cast<UINT>(vertices.size() * sizeof(Vertex3D));
    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = vertices.data();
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
    *this = std::move(next);
    return true;
}

void MeshRenderer::Draw() const
{
    ID3D11DeviceContext* context = Renderer::GetInstance()->GetContext();
    if (!context || !IsValid())
        return;
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11Buffer* vertices = m_VertexBuffer.Get();
    constexpr UINT stride = sizeof(Vertex3D), offset = 0;
    context->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
    context->IASetIndexBuffer(m_IndexBuffer.Get(), DXGI_FORMAT_R32_UINT, 0);
    context->DrawIndexed(m_IndexCount, 0, 0);
}
