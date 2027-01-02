#include "Object/Terrain/StageTerrainBase.h"

#include "Graphics/Model/ModelRenderer.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <DirectXCollision.h>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/ShaderSlots.h"
#include "Graphics/Model/MeshBase.h"

#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

namespace
{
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

    BlendBuffer MakeBlendBuffer(const TerrainBlendSettings& blend, const TerrainEffectToggles& effects)
    {
        const Vector3 slopeTint = effects.IsSlopeShadeEnabled ? blend.SlopeShadeTint : Vector3::One;
        return BlendBuffer{blend.MaskScale, blend.MaskLow, blend.MaskHigh, blend.DistanceStart, blend.DistanceEnd,
            effects.IsDistanceDetailEnabled ? blend.FarUvScale : 1.0f,
            effects.IsTextureBlendEnabled ? blend.Opacity : 0.0f,
            effects.IsSlopeShadeEnabled ? blend.SlopeShadeStrength : 0.0f,
            blend.SlopeShadeLow, blend.SlopeShadeHigh, blend.VariationScale,
            effects.IsColorVariationEnabled ? blend.VariationStrength : 0.0f,
            {blend.VariationLowTint.x, blend.VariationLowTint.y, blend.VariationLowTint.z}, blend.VariationHeightLow,
            {blend.VariationHighTint.x, blend.VariationHighTint.y, blend.VariationHighTint.z}, blend.VariationHeightHigh,
            {slopeTint.x, slopeTint.y, slopeTint.z}, 0.0f};
    }
}

// ===== 準備 =====

StageTerrainBase::StageTerrainBase(const Color& color) : m_Color(color)
{
    Collider collider;
    collider.type = ColliderType::Stage;
    m_TerrainColliderId = AddCollider(std::move(collider)).GetId();
}

bool StageTerrainBase::Initialize(std::string& error, const std::string& texturePath, const TerrainBlendSettings* blend,
    const TerrainEffectToggles& effects, bool isAlphaCutout)
{
    error.clear();
    Update(0.0f);
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    std::string vertexShaderPath = "shader/SU_VS.cso";
    std::string pixelShaderPath = "shader/SU_Toon_AlphaDitherPS.cso";
    if (blend)
    {
        pixelShaderPath = "shader/TerrainBlendPS.cso";
    }
    if (isAlphaCutout)
    {
        vertexShaderPath = "shader/PlatformAtlasVS.cso";
        pixelShaderPath = "shader/PlatformAtlasToonPS.cso";
        m_CutoutShadowShader = resources->LoadShader(vertexShaderPath, "shader/PlatformAtlasShadowPS.cso", error);
        if (!m_CutoutShadowShader) return false;
        if (!m_Dust.Initialize(error)) return false;
    }
    std::shared_ptr<const Shader> shader = resources->LoadShader(vertexShaderPath, pixelShaderPath, error);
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
        const BlendBuffer values = MakeBlendBuffer(*blend, effects);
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
    if (!m_Model && !RebuildModel(GetMesh(), error))
    {
        return false;
    }
    m_Shader = std::move(shader);
    return true;
}

#if defined(_DEBUG)
void StageTerrainBase::SetVisualEffects(const TerrainBlendSettings& blend, const TerrainEffectToggles& effects)
{
    if (!m_BlendBuffer) return;
    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        if (ID3D11DeviceContext* context = renderer->GetContext())
        {
            const BlendBuffer values = MakeBlendBuffer(blend, effects);
            context->UpdateSubresource(m_BlendBuffer.Get(), 0, nullptr, &values, 0, 0);
        }
    }
}
#endif

void StageTerrainBase::SetCollisionEnabled(bool isEnabled)
{
    if (Collider* collider = GetTerrainCollider())
    {
        collider->IsEnabled = isEnabled;
    }
}

void StageTerrainBase::OnTransformApplied()
{
    NormalizeTransform();
    UpdateCollision();
}

// ===== 毎フレーム =====

void StageTerrainBase::Update(float deltaTime)
{
    (void)deltaTime;
    NormalizeTransform();
    const Collider* collider = GetTerrainCollider();
    if (collider && collider->IsEnabled)
    {
        UpdateCollision();
    }
}

#if defined(_DEBUG)
bool StageTerrainBase::GetEditorModelBounds(BoundingBoxAABB& outBounds, Matrix& outWorld) const
{
    if (!m_Model) return false;
    const Vector3 halfSize = m_Model->GetLocalSize() * 0.5f;
    const Vector3 center = m_Model->GetLocalCenter();
    outBounds = {center - halfSize, center + halfSize};
    outWorld = GetWorldMatrix();
    return true;
}
#endif

void StageTerrainBase::Draw()
{
    DrawAt(GetWorldMatrix(), GetTerrainCollider());
}

void StageTerrainBase::DrawAt(const Matrix& world, const Collider* collider)
{
    if (!m_Shader || !m_Model || !m_Model->IsValid())
    {
        return;
    }
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    if (collider && collider->shape == ColliderShape::Heightfield)
    {
        // メイン描画だけを省く。画面外の地形も影は落とす。
        DirectX::BoundingFrustum viewFrustum;
        DirectX::BoundingFrustum::CreateFromMatrix(viewFrustum, renderer->GetProjectionMatrix());
        DirectX::BoundingOrientedBox localBounds;
        localBounds.Center = m_Model->GetLocalCenter();
        localBounds.Extents = m_Model->GetLocalSize() * 0.5f;
        DirectX::BoundingOrientedBox viewBounds;
        localBounds.Transform(viewBounds, world * renderer->GetViewMatrix());
        if (viewFrustum.Contains(viewBounds) == DirectX::DISJOINT) return;
    }

    const CameraInteractionSettings& cameraInteraction = m_CameraInteraction.GetSettings();
    ModelDrawSettings settings = ModelRenderer::GetObjectDrawSettings(cameraInteraction, m_CameraInteraction.GetOpacity());
    if (cameraInteraction.IsOcclusionFadeEnabled && settings.CameraOpacity < 1.0f && collider && collider->IsEnabled)
    {
        if (collider->shape == ColliderShape::Cylinder || collider->shape == ColliderShape::OBB)
        {
            // 内側から見える面にも遮蔽フェードをかけるため、内側にいる間だけ両面を描く。
            const Vector3& cameraPosition = renderer->GetCameraPosition();
            const Segment cameraPoint{cameraPosition, cameraPosition};
            float hitT = 0.0f;
            settings.IsDoubleSided = IntersectSegment(cameraPoint, *collider, hitT);
        }
    }
    settings.IsTextureColorUsed = m_CutoutShadowShader != nullptr;
    if (m_BlendTexture && m_BlendBuffer)
    {
        ID3D11DeviceContext* context = renderer->GetContext();
        if (!context) return;

        m_BlendTexture->SetGpu(ShaderSlots::kTerrainBlendTexture);
        ID3D11Buffer* buffer = m_BlendBuffer.Get();
        context->PSSetConstantBuffers(ShaderSlots::kTerrainBlend, 1, &buffer);
    }
    m_Dust.Bind();
    // 地面の攻撃予告は、この値が残った画素（手前に角色などが無い地形）だけに映る。
    renderer->SetStencilReference(Renderer::kStencilGroundDecalReceiver);
    ModelRenderer::Draw(*m_Model, *m_Shader, world, m_Appearance, settings);
    renderer->SetStencilReference(0);
}

void StageTerrainBase::DrawShadow()
{
    DrawShadowAt(GetWorldMatrix());
}

void StageTerrainBase::DrawShadowAt(const Matrix& world)
{
    if (!m_Shader || !m_Model || !m_Model->IsValid()) return;

    if (m_CutoutShadowShader && m_TerrainTexture)
    {
        ModelRenderer::DrawShadow(*m_Model, *m_CutoutShadowShader, world, *m_TerrainTexture);
        return;
    }
    ModelRenderer::DrawShadow(*m_Model, *m_Shader, world);
}

// ===== 細部 =====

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
    const Vector3 rotation = GetLocalTransform().GetRotation();
    const auto finite = [](float value) { return std::isfinite(value) ? value : 0.0f; };
    SetLocalRotation((IsYawOnly()) ? Vector3(0.0f, finite(rotation.y), 0.0f)
                                        : Vector3(finite(rotation.x), finite(rotation.y), finite(rotation.z)));
    const Vector3 scale = GetLocalTransform().GetScale();
    SetLocalScale({PositiveDimension(scale.x), PositiveDimension(scale.y), PositiveDimension(scale.z)});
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
    std::shared_ptr<StaticModel> model = std::make_shared<StaticModel>();
    if (!model->Create(source, {m_TerrainTexture}, error))
    {
        return false;
    }
    m_Model = std::move(model);
    return true;
}
