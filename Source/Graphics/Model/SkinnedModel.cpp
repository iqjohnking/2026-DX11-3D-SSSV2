#include "Graphics/Model/SkinnedModel.h"

#include <limits>
#include <utility>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ModelAppearance.h"

bool SkinnedModel::Create(
    const SkinnedModelData& source,
    const std::vector<std::shared_ptr<const Texture>>& textures,
    std::string& error)
{
    error.clear();
    ID3D11Device* device = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        device = renderer->GetDevice();
    }
    if (!device || source.Meshes.empty() || textures.size() != source.Materials.size())
    {
        error = "Renderer or skinned model data is not ready.";
        return false;
    }
    SkinnedModel next;
    next.m_Skeleton = source.SkeletonData;
    next.m_SourceMeshes = source.Meshes;
    next.m_Warnings = source.Warnings;
    next.m_Materials.resize(source.Materials.size());
    for (std::size_t i = 0; i < source.Materials.size(); ++i)
    {
        next.m_Materials[i].Create(source.Materials[i], textures[i]);
    }
    const float boundLimit = std::numeric_limits<float>::max();
    next.m_LocalBounds = {{boundLimit, boundLimit, boundLimit}, {-boundLimit, -boundLimit, -boundLimit}};
    for (const SkinnedMeshData& sourceMesh : source.Meshes)
    {
        if (sourceMesh.MaterialIndex >= next.m_Materials.size())
        {
            error = "Invalid skinned material index.";
            return false;
        }
        for (const SkinnedVertex3D& vertex : sourceMesh.Vertices)
        {
            const DirectX::SimpleMath::Vector3& point = vertex.Vertex.Position;
            next.m_LocalBounds.Min = DirectX::SimpleMath::Vector3::Min(next.m_LocalBounds.Min, point);
            next.m_LocalBounds.Max = DirectX::SimpleMath::Vector3::Max(next.m_LocalBounds.Max, point);
        }
        Mesh mesh;
        mesh.MaterialIndex = sourceMesh.MaterialIndex;
        if (!mesh.Renderer.Create(sourceMesh.Vertices, sourceMesh.Indices, error)) return false;

        next.m_Meshes.push_back(std::move(mesh));
    }
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof(MaterialData);
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(device->CreateBuffer(&desc, nullptr, next.m_MaterialBuffer.GetAddressOf())))
    {
        error = "Failed to create skinned material buffer.";
        return false;
    }
    *this = std::move(next);
    return true;
}

void SkinnedModel::Draw(
    const DirectX::SimpleMath::Matrix& world,
    const InstanceOverride& instanceOverride,
    const std::vector<std::shared_ptr<const Texture>>& textureOverrides,
    std::span<const SkinnedMeshReplacement> replacements) const
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context || !m_MaterialBuffer) return;

    renderer->SetModelOutline({}, false);
    renderer->SetWorldMatrix(world);
    renderer->SetInstanceOverride(instanceOverride);
    for (std::size_t i = 0; i < m_Meshes.size(); ++i)
    {
        const Mesh& mesh = m_Meshes[i];
        const ModelMaterial& material = m_Materials[mesh.MaterialIndex];
        const std::shared_ptr<const Texture> textureOverride = (mesh.MaterialIndex < textureOverrides.size())
            ? textureOverrides[mesh.MaterialIndex] : nullptr;
        material.SetGpu(m_MaterialBuffer.Get(), textureOverride);
        GetMeshRenderer(i, replacements).Draw();
    }
}

void SkinnedModel::Draw(
    const DirectX::SimpleMath::Matrix& world,
    const ModelAppearance& appearance,
    std::span<const SkinnedMeshReplacement> replacements,
    float faceOutlineScale) const
{
    Draw(world, appearance.Parameters, appearance.GetTextureOverrides(), replacements);
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context || !m_MaterialBuffer || !appearance.Outline.IsEnabled)
    {
        return;
    }

    Microsoft::WRL::ComPtr<ID3D11RasterizerState> previousRasterizer;
    context->RSGetState(previousRasterizer.GetAddressOf());
    renderer->SetCullMode(D3D11_CULL_FRONT);
    renderer->SetModelOutline(appearance.Outline, true, faceOutlineScale);
    // 骨行列は本体と同じものを借用し、ここではアニメーションを更新しない。
    const std::vector<std::shared_ptr<const Texture>>& textureOverrides = appearance.GetTextureOverrides();
    for (std::size_t i = 0; i < m_Meshes.size(); ++i)
    {
        const Mesh& mesh = m_Meshes[i];
        const std::shared_ptr<const Texture> textureOverride = (mesh.MaterialIndex < textureOverrides.size())
            ? textureOverrides[mesh.MaterialIndex] : nullptr;
        m_Materials[mesh.MaterialIndex].SetGpu(m_MaterialBuffer.Get(), textureOverride);
        GetMeshRenderer(i, replacements).DrawGeometry();
    }
    renderer->SetModelOutline(appearance.Outline, false);
    context->RSSetState(previousRasterizer.Get());
}

void SkinnedModel::DrawGeometry(
    const DirectX::SimpleMath::Matrix& world,
    std::span<const SkinnedMeshReplacement> replacements) const
{
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        renderer->SetWorldMatrix(world);
    }
    for (std::size_t i = 0; i < m_Meshes.size(); ++i)
    {
        GetMeshRenderer(i, replacements).DrawGeometry();
    }
}

const MeshRenderer& SkinnedModel::GetMeshRenderer(std::size_t index, std::span<const SkinnedMeshReplacement> replacements) const
{
    for (const SkinnedMeshReplacement& replacement : replacements)
    {
        if (replacement.MeshIndex == index && replacement.Geometry && replacement.Geometry->IsValid())
        {
            return *replacement.Geometry;
        }
    }
    return m_Meshes[index].Renderer;
}
