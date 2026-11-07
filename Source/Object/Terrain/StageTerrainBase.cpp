#include "Object/Terrain/StageTerrainBase.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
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
    return std::isfinite(value) ? std::max(value, 0.01f) : 0.01f;
}

void StageTerrainBase::NormalizeTransform()
{
    Transform& transform = GetTransform();
    const Vector3 rotation = transform.GetRotation();
    transform.SetRotation({0.0f, std::isfinite(rotation.y) ? rotation.y : 0.0f, 0.0f});
    const Vector3 scale = transform.GetScale();
    transform.SetScale({PositiveDimension(scale.x), PositiveDimension(scale.y), PositiveDimension(scale.z)});
}

bool StageTerrainBase::Initialize(std::string& error)
{
    error.clear();
    Update(0.0f);
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }
    std::shared_ptr<const Shader> shader = resources->LoadShader(
        "shader/SU_VS.cso",
        "shader/SU_Toon_AlphaDitherPS.cso",
        error);
    if (!shader)
    {
        return false;
    }
    // 小さな手続き画像を使うため、地形専用の画像ファイルは必要ない。
    std::shared_ptr<Texture> texture = std::make_shared<Texture>();
    if (!texture->CreateCheckerboard())
    {
        error = "Failed to create the terrain checkerboard.";
        return false;
    }
    m_TerrainTexture = std::move(texture);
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

void StageTerrainBase::SetCameraObstacleMode(CameraObstacleMode mode)
{
    if (Collider* collider = GetTerrainCollider())
    {
        collider->CameraObstacle = mode;
    }
}

void StageTerrainBase::UpdateCameraFade(bool isOccluding, float targetOpacity, float fadeRate, float restoreRate, float deltaTime)
{
    const float target = isOccluding ? targetOpacity : 1.0f;
    const float rate = isOccluding ? fadeRate : restoreRate;
    m_CameraOpacity += (target - m_CameraOpacity) * (1.0f - std::exp(-rate * deltaTime));
    constexpr float kOpacityEpsilon = 0.0001f;
    if (std::abs(target - m_CameraOpacity) <= kOpacityEpsilon)
    {
        m_CameraOpacity = target;
    }
}

void StageTerrainBase::Draw()
{
    if (!m_Shader || !m_Model.IsValid())
    {
        return;
    }
    m_Shader->SetGpu();
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    renderer->BindToonForDraw();
    // V1 の地形と同じく、近距離フェードを使い、遠距離で地形を消さない。
    renderer->BindAlphaDitherWithoutFarFade(m_CameraOpacity);
    m_Model.Draw(GetTransform().GetWorldMatrix(), m_Appearance);
}

void StageTerrainBase::DrawShadow()
{
    if (!m_Shader || !m_Model.IsValid()) return;

    if (const std::shared_ptr<Renderer> renderer = Renderer::GetInstance())
    {
        renderer->SetCullMode(D3D11_CULL_FRONT);
    }
    m_Shader->SetVertexGpu();
    m_Model.DrawGeometry(GetTransform().GetWorldMatrix());
}
