#include "StaticModel.h"

#include <cstddef>
#include <utility>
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
        if (mesh.MaterialIndex >= next.m_Materials.size())
        {
            error = "Mesh data is invalid or too large: " + mesh.Name;
            return false;
        }
        Mesh gpuMesh;
        gpuMesh.MaterialIndex = mesh.MaterialIndex;
        if (!gpuMesh.Renderer.Create(mesh.Vertices, mesh.Indices, error))
        {
            error += ": " + mesh.Name;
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
    ID3D11Buffer* materialBuffer = m_MaterialBuffer.Get();
    context->PSSetConstantBuffers(ShaderSlots::Material, 1, &materialBuffer);
    for (const auto& mesh : m_Meshes)
    {
        const auto& material = m_Materials[mesh.MaterialIndex];
        context->UpdateSubresource(m_MaterialBuffer.Get(), 0, nullptr, &material.GetParameters(), 0, 0);
        // 読み込まれていない材質でも nullptr をバインドし、前の画像を残さない。
        material.SetTextureGpu(ShaderSlots::DiffuseTexture);
        mesh.Renderer.Draw();
    }
}
