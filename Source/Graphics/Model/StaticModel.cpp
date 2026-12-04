#include "Graphics/Model/StaticModel.h"

#include <cstddef>
#include <limits>
#include <utility>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/ModelAppearance.h"

// ===== 準備 =====

bool StaticModel::Create(
    const ModelData& source,
    const std::vector<std::shared_ptr<const Texture>>& textures,
    std::string& error)
{
    error.clear();
    ID3D11Device* device = nullptr;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        device = renderer->GetDevice();
    }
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
    {
        next.m_Materials[i].Create(source.Materials[i], textures[i]);
        next.m_MaterialNames.push_back(source.Materials[i].Name);
    }
    using DirectX::SimpleMath::Vector3;
    const float maximum = std::numeric_limits<float>::max();
    Vector3 boundsMin(maximum, maximum, maximum);
    Vector3 boundsMax(-maximum, -maximum, -maximum);
    for (const ModelMeshData& mesh : source.Meshes)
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
        for (const Vertex3D& vertex : mesh.Vertices)
        {
            boundsMin = Vector3::Min(boundsMin, vertex.Position);
            boundsMax = Vector3::Max(boundsMax, vertex.Position);
        }
    }
    next.m_LocalSize = boundsMax - boundsMin;
    next.m_LocalCenter = (boundsMin + boundsMax) * 0.5f;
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

// ===== 毎フレーム =====

void StaticModel::Draw(
    const DirectX::SimpleMath::Matrix& world,
    const InstanceOverride& instanceOverride,
    const std::vector<std::shared_ptr<const Texture>>& textureOverrides,
    bool isTextureColorUsed) const
{
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context || !IsValid())
    {
        return;
    }
    renderer->SetModelOutline({}, false);
    renderer->SetWorldMatrix(world);
    renderer->SetInstanceOverride(instanceOverride);
    for (const StaticModel::Mesh& mesh : m_Meshes)
    {
        const ModelMaterial& material = m_Materials[mesh.MaterialIndex];
        const std::shared_ptr<const Texture> textureOverride = (mesh.MaterialIndex < textureOverrides.size())
            ? textureOverrides[mesh.MaterialIndex] : nullptr;
        material.SetGpu(m_MaterialBuffer.Get(), textureOverride, isTextureColorUsed);
        mesh.Renderer.Draw();
    }
}

void StaticModel::Draw(
    const DirectX::SimpleMath::Matrix& world,
    const ModelAppearance& appearance,
    bool isTextureColorUsed) const
{
    Draw(world, appearance.Parameters, appearance.GetTextureOverrides(), isTextureColorUsed);
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context || !IsValid() || !appearance.Outline.IsEnabled)
    {
        return;
    }

    Microsoft::WRL::ComPtr<ID3D11RasterizerState> previousRasterizer;
    context->RSGetState(previousRasterizer.GetAddressOf());
    renderer->SetCullMode(D3D11_CULL_FRONT);
    renderer->SetModelOutline(appearance.Outline, true);
    // 本体と同じ深度・透明裁切を使い、後から描くオブジェクトにも遮蔽を残す。
    const std::vector<std::shared_ptr<const Texture>>& textureOverrides = appearance.GetTextureOverrides();
    for (const StaticModel::Mesh& mesh : m_Meshes)
    {
        const std::shared_ptr<const Texture> textureOverride = (mesh.MaterialIndex < textureOverrides.size())
            ? textureOverrides[mesh.MaterialIndex] : nullptr;
        m_Materials[mesh.MaterialIndex].SetGpu(m_MaterialBuffer.Get(), textureOverride, isTextureColorUsed);
        // 外輪郭には F2 の法線を重ねない。
        mesh.Renderer.DrawGeometry();
    }
    renderer->SetModelOutline(appearance.Outline, false);
    context->RSSetState(previousRasterizer.Get());
}

void StaticModel::DrawGeometry(const DirectX::SimpleMath::Matrix& world) const
{
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        renderer->SetWorldMatrix(world);
    }
    for (const StaticModel::Mesh& mesh : m_Meshes)
    {
        mesh.Renderer.DrawGeometry();
    }
}

// ===== 細部 =====

int StaticModel::FindMaterialIndex(const std::string& name) const
{
    for (std::size_t i = 0; i < m_MaterialNames.size(); ++i)
    {
        if (m_MaterialNames[i] == name)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}
