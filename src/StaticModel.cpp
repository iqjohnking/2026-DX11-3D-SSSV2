#include "StaticModel.h"

#include <limits>
#include <cstddef>
#include "Renderer.h"
#include "ShaderSlots.h"

bool StaticModel::Create(const ModelData& source,
    const std::vector<std::shared_ptr<Texture>>& textures, std::string& error)
{
    error.clear();
    ID3D11Device* device = Renderer::GetInstance()->GetDevice();
    if (!device || source.Meshes.empty() || source.Materials.empty() ||
        textures.size() != source.Materials.size())
    {
        error = "Renderer or model data is not ready.";
        return false;
    }
    // 成功するまで以前のモデルを置き換えない。途中の GPU リソースは自動で解放する。
    StaticModel next;
    next.m_Warnings = source.Warnings;
    next.m_Materials.resize(source.Materials.size());
    for (size_t i = 0; i < source.Materials.size(); ++i)
        next.m_Materials[i].Create(source.Materials[i], textures[i]);
    for (const auto& mesh : source.Meshes)
    {
        if (mesh.Vertices.empty() || mesh.Indices.empty() || mesh.Indices.size() % 3 != 0 ||
            mesh.MaterialIndex >= next.m_Materials.size() ||
            mesh.Vertices.size() > (std::numeric_limits<UINT>::max)() / sizeof(Vertex3D) ||
            mesh.Indices.size() > (std::numeric_limits<UINT>::max)() / sizeof(unsigned int))
        {
            error = "Mesh data is invalid or too large: " + mesh.Name;
            return false;
        }
        for (const auto index : mesh.Indices)
            if (index >= mesh.Vertices.size())
            {
                error = "Mesh vertex index is out of range: " + mesh.Name;
                return false;
            }
        Mesh gpuMesh;
        gpuMesh.MaterialIndex = mesh.MaterialIndex;
        gpuMesh.IndexCount = static_cast<UINT>(mesh.Indices.size());
        D3D11_BUFFER_DESC desc{};
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        desc.ByteWidth = static_cast<UINT>(mesh.Vertices.size() * sizeof(Vertex3D));
        D3D11_SUBRESOURCE_DATA data{};
        data.pSysMem = mesh.Vertices.data();
        if (FAILED(device->CreateBuffer(&desc, &data, gpuMesh.Vertices.GetAddressOf())))
        {
            error = "Failed to create vertex buffer: " + mesh.Name;
            return false;
        }
        desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
        desc.ByteWidth = static_cast<UINT>(mesh.Indices.size() * sizeof(unsigned int));
        data.pSysMem = mesh.Indices.data();
        if (FAILED(device->CreateBuffer(&desc, &data, gpuMesh.Indices.GetAddressOf())))
        {
            error = "Failed to create index buffer: " + mesh.Name;
            return false;
        }
        next.m_Meshes.push_back(std::move(gpuMesh));
    }
    static_assert(sizeof(MaterialData) == 80);
    static_assert(offsetof(MaterialData, TextureEnable) == 68);
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof(MaterialData);
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(device->CreateBuffer(&desc, nullptr, next.m_MaterialBuffer.GetAddressOf())))
    {
        error = "Failed to create material constant buffer.";
        return false;
    }
    *this = std::move(next);
    return true;
}
void StaticModel::Draw(const DirectX::SimpleMath::Matrix& world) const
{
    const auto renderer = Renderer::GetInstance();
    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context || !IsValid())
        return;
    renderer->SetWorldMatrix(world);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11Buffer* materialBuffer = m_MaterialBuffer.Get();
    context->PSSetConstantBuffers(ShaderSlots::Material, 1, &materialBuffer);
    for (const auto& mesh : m_Meshes)
    {
        const auto& material = m_Materials[mesh.MaterialIndex];
        context->UpdateSubresource(m_MaterialBuffer.Get(), 0, nullptr, &material.GetParameters(), 0, 0);
        // 読み込まれていない材質でも nullptr をバインドし、前の画像を残さない。
        material.SetTextureGpu(ShaderSlots::DiffuseTexture);
        ID3D11Buffer* vertices = mesh.Vertices.Get();
        constexpr UINT stride = sizeof(Vertex3D), offset = 0;
        context->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
        context->IASetIndexBuffer(mesh.Indices.Get(), DXGI_FORMAT_R32_UINT, 0);
        context->DrawIndexed(mesh.IndexCount, 0, 0);
    }
}
