#include "StageTerrainBase.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "MeshBase.h"
#include "ResourceManager.h"
#include "Shader.h"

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
    auto& transform = GetTransform();
    const auto rotation = transform.GetRotation();
    transform.SetRotation({0.0f, std::isfinite(rotation.y) ? rotation.y : 0.0f, 0.0f});
    const auto scale = transform.GetScale();
    transform.SetScale({PositiveDimension(scale.x), PositiveDimension(scale.y), PositiveDimension(scale.z)});
}

bool StageTerrainBase::Initialize(std::string& error)
{
    error.clear();
    Update(0.0f);
    auto shader = ResourceManager::GetInstance()->LoadShader(
        "shader/StaticModelVS.cso", "shader/StaticModelPS.cso", error);
    if (!shader)
        return false;
    // 小さな手続き画像を使うため、地形専用の画像ファイルは必要ない。
    auto texture = std::make_shared<Texture>();
    if (!texture->CreateCheckerboard())
    {
        error = "Failed to create the terrain checkerboard.";
        return false;
    }
    ModelData source;
    ModelMeshData mesh;
    mesh.Name = "StageTerrain";
    mesh.Vertices = GetMesh().GetVertices();
    mesh.Indices = GetMesh().GetIndices();
    // 現在の静的 Shader は非ライティング。地形の面だけに明暗を付ける。
    Vector3 lightDirection(-0.4f, 0.8f, -0.3f);
    lightDirection.Normalize();
    for (auto& vertex : mesh.Vertices)
    {
        const float shade = 0.55f + 0.45f * std::max(vertex.Normal.Dot(lightDirection), 0.0f);
        vertex.Color = Color(shade, shade, shade, 1.0f);
    }
    source.Meshes.push_back(std::move(mesh));
    ModelMaterialData material;
    material.Parameters.Diffuse = m_Color;
    source.Materials.push_back(material);
    StaticModel model;
    if (!model.Create(source, {texture}, error))
        return false;
    m_Model = std::move(model);
    m_Shader = std::move(shader);
    return true;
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
        return;
    m_Shader->SetGpu();
    m_Model.Draw(GetTransform().GetWorldMatrix());
}
