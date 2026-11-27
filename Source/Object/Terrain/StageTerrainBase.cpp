#include "Object/Terrain/StageTerrainBase.h"

#include "Graphics/Model/ModelRenderer.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/ShaderSlots.h"
#include "Scene/Definition/SceneDefinition.h"
#include "Graphics/Model/MeshBase.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

StageTerrainBase::StageTerrainBase(const Color& color) : m_Color(color)
{
    Collider collider;
    collider.kind = ColliderKind::Stage;
    m_TerrainColliderId = AddCollider(std::move(collider)).GetId();
}

float StageTerrainBase::PositiveDimension(float value)
{
    if (std::isfinite(value))
    {
        return std::max(value, 0.01f);
    }
    return 0.01f;
}

void StageTerrainBase::NormalizeTransform()
{
    Transform& transform = GetTransform();
    const Vector3 rotation = transform.GetRotation();
    transform.SetRotation({0.0f, std::isfinite(rotation.y) ? rotation.y : 0.0f, 0.0f});
    const Vector3 scale = transform.GetScale();
    transform.SetScale({PositiveDimension(scale.x), PositiveDimension(scale.y), PositiveDimension(scale.z)});
}

bool StageTerrainBase::Initialize(std::string& error, const std::string& texturePath, const TerrainBlendSettings* blend)
{
    error.clear();
    Update(0.0f);
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    std::string pixelShaderPath = "shader/SU_Toon_AlphaDitherPS.cso";
    if (blend)
    {
        pixelShaderPath = "shader/TerrainBlendPS.cso";
    }
    std::shared_ptr<const Shader> shader = resources->LoadShader("shader/SU_VS.cso", pixelShaderPath, error);
    if (!shader)
    {
        return false;
    }
    std::shared_ptr<const Texture> terrainTexture;
    if (texturePath.empty())
    {
        std::shared_ptr<Texture> checkerboard = std::make_shared<Texture>();
        if (!checkerboard->CreateCheckerboard())
        {
            error = "Failed to create the terrain checkerboard.";
            return false;
        }
        terrainTexture = std::move(checkerboard);
    }
    else
    {
        terrainTexture = resources->LoadTexture(texturePath, error);
        if (!terrainTexture)
        {
            return false;
        }
    }
    if (blend)
    {
        m_BlendTexture = resources->LoadTexture(blend->Texture, error);
        if (!m_BlendTexture) return false;

        const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
        if (!renderer)
        {
            error = "Renderer is unavailable.";
            return false;
        }
        ID3D11Device* device = renderer->GetDevice();
        if (!device)
        {
            error = "Renderer device is unavailable.";
            return false;
        }
        struct BlendBuffer
        {
            float MaskScale;
            float MaskLow;
            float MaskHigh;
            float DistanceStart;
            float DistanceEnd;
            float FarUvScale;
            float Opacity;
            float SlopeShadeStrength;
            float SlopeShadeLow;
            float SlopeShadeHigh;
            float VariationScale;
            float VariationStrength;
            DirectX::XMFLOAT3 VariationLowTint;
            float VariationHeightLow;
            DirectX::XMFLOAT3 VariationHighTint;
            float VariationHeightHigh;
            DirectX::XMFLOAT3 SlopeShadeTint;
            float Padding;
        };
        static_assert(sizeof(BlendBuffer) == 96);
        static_assert(offsetof(BlendBuffer, VariationScale) == 40);
        static_assert(offsetof(BlendBuffer, VariationLowTint) == 48);
        static_assert(offsetof(BlendBuffer, VariationHighTint) == 64);
        static_assert(offsetof(BlendBuffer, SlopeShadeTint) == 80);
        static_assert(offsetof(BlendBuffer, MaskScale) == 0);
        static_assert(offsetof(BlendBuffer, MaskLow) == 4);
        static_assert(offsetof(BlendBuffer, MaskHigh) == 8);
        static_assert(offsetof(BlendBuffer, DistanceStart) == 12);
        static_assert(offsetof(BlendBuffer, DistanceEnd) == 16);
        static_assert(offsetof(BlendBuffer, FarUvScale) == 20);
        static_assert(offsetof(BlendBuffer, Opacity) == 24);
        static_assert(offsetof(BlendBuffer, SlopeShadeStrength) == 28);
        static_assert(offsetof(BlendBuffer, SlopeShadeLow) == 32);
        static_assert(offsetof(BlendBuffer, SlopeShadeHigh) == 36);
        const BlendBuffer values{blend->MaskScale, blend->MaskLow, blend->MaskHigh,
            blend->DistanceStart, blend->DistanceEnd, blend->FarUvScale, blend->Opacity, blend->SlopeShadeStrength,
            blend->SlopeShadeLow, blend->SlopeShadeHigh, blend->VariationScale, blend->VariationStrength,
            {blend->VariationLowTint.x, blend->VariationLowTint.y, blend->VariationLowTint.z}, blend->VariationHeightLow,
            {blend->VariationHighTint.x, blend->VariationHighTint.y, blend->VariationHighTint.z}, blend->VariationHeightHigh,
            {blend->SlopeShadeTint.x, blend->SlopeShadeTint.y, blend->SlopeShadeTint.z}, 0.0f};
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = sizeof(values);
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        D3D11_SUBRESOURCE_DATA initialData{};
        initialData.pSysMem = &values;
        if (FAILED(device->CreateBuffer(&desc, &initialData, m_BlendBuffer.GetAddressOf())))
        {
            error = "Failed to create terrain blend buffer.";
            return false;
        }
    }
    m_TerrainTexture = std::move(terrainTexture);
    if (!RebuildModel(GetMesh(), error))
    {
        return false;
    }
    m_Shader = std::move(shader);
    return true;
}

bool StageTerrainBase::RebuildModel(const MeshBase& sourceMesh, std::string& error)
{
    if (!m_TerrainTexture)
    {
        error.clear();
        return true;
    }
    ModelData source;
    ModelMeshData mesh;
    mesh.Name = "StageTerrain";
    mesh.Vertices = sourceMesh.GetVertices();
    mesh.Indices = sourceMesh.GetIndices();
    // 面の明暗は Toon Shader がワールド法線と場面の光源から計算する。
    source.Meshes.push_back(std::move(mesh));
    ModelMaterialData material;
    material.Parameters.Diffuse = m_Color;
    source.Materials.push_back(material);
    StaticModel model;
    if (!model.Create(source, {m_TerrainTexture}, error))
    {
        return false;
    }
    m_Model = std::move(model);
    return true;
}

void StageTerrainBase::SetTransform(const Transform& transform)
{
    ObjectBase::SetTransform(transform);
    NormalizeTransform();
    UpdateCollision();
}

void StageTerrainBase::Update(float deltaTime)
{
    (void)deltaTime;
    NormalizeTransform();
    UpdateCollision();
}

void StageTerrainBase::Draw()
{
    if (!m_Shader || !m_Model.IsValid())
    {
        return;
    }
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    ModelDrawSettings settings = ModelRenderer::GetObjectDrawSettings(
        m_CameraInteraction.GetSettings(), m_CameraInteraction.GetOpacity());
    if (m_BlendTexture && m_BlendBuffer)
    {
        ID3D11DeviceContext* context = renderer->GetContext();
        if (!context) return;

        m_BlendTexture->SetGpu(ShaderSlots::kTerrainBlendTexture);
        ID3D11Buffer* buffer = m_BlendBuffer.Get();
        context->PSSetConstantBuffers(ShaderSlots::kTerrainBlend, 1, &buffer);
    }
    // 地面の予告圈は、この値が残った画素（手前に角色などが無い地形）だけに映る。
    renderer->SetStencilReference(Renderer::kStencilGroundDecalReceiver);
    ModelRenderer::Draw(m_Model, *m_Shader, GetTransform().GetWorldMatrix(), m_Appearance, settings);
    renderer->SetStencilReference(0);
}

void StageTerrainBase::DrawShadow()
{
    if (!m_Shader || !m_Model.IsValid()) return;

    ModelRenderer::DrawShadow(m_Model, *m_Shader, GetTransform().GetWorldMatrix());
}
