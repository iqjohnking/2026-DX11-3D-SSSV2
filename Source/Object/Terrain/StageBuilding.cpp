#include "Object/Terrain/StageBuilding.h"

#include <array>
#include <utility>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/Texture.h"
#include "Graphics/Model/StaticModel.h"
#include "Object/Terrain/StageBuildingCollisionLoader.h"
#include "Resource/ResourceManager.h"
#include "Scene/Definition/SceneObjectType.h"

using namespace DirectX::SimpleMath;

StageBuilding::StageBuilding(int modelIndex) : m_ModelIndex(modelIndex) {}

namespace
{
    constexpr std::array<const char*, kStageBuildingModelCount> kModelPaths =
    {
        "assets/model/buildings/building_01_smooth.obj",
        "assets/model/buildings/building_02_smooth.obj",
        "assets/model/buildings/building_03_smooth.obj",
        "assets/model/buildings/building_04_smooth.obj",
        "assets/model/buildings/building_05_smooth.obj",
        "assets/model/buildings/building_06_smooth.obj",
        "assets/model/buildings/building_07_smooth.obj",
        "assets/model/buildings/building_08_smooth.obj",
        "assets/model/buildings/building_09_smooth.obj",
        "assets/model/buildings/building_10_smooth.obj",
        "assets/model/buildings/building_11_smooth.obj",
    };
}

std::shared_ptr<const StaticModel> StageBuilding::LoadModel(int modelIndex, std::string& error)
{
    if (modelIndex < 1 || modelIndex > kStageBuildingModelCount)
    {
        error = "Building model index must be 1 to " + std::to_string(kStageBuildingModelCount) + ".";
        return nullptr;
    }
    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return nullptr;
    }
    return resources->LoadModel(kModelPaths[static_cast<std::size_t>(modelIndex - 1)], error);
}

bool StageBuilding::Initialize(std::string& error)
{
    m_Model = LoadModel(m_ModelIndex, error);
    if (!m_Model) return false;

    const std::shared_ptr<ResourceManager> resources = ResourceManager::GetInstance();
    if (!resources)
    {
        error = "ResourceManager is unavailable.";
        return false;
    }

    m_Shader = resources->LoadShader("shader/SU_VS.cso", "shader/BuildingToonPS.cso", error);
    if (!m_Shader) return false;

    m_ShadowShader = resources->LoadShader("shader/SU_VS.cso", "shader/BuildingShadowPS.cso", error);
    if (!m_ShadowShader) return false;

    m_Texture = resources->LoadTexture("assets/model/buildings/diffuse_.png", error);
    if (!m_Texture) return false;

    // 元の素材には MTL がないため、OBJ の材質に同梱の画像を割り当てる。
    const int materialIndex = m_Model->FindMaterialIndex("mat0");
    if (materialIndex < 0)
    {
        error = "Building model is missing the mat0 material: " + std::string(kModelPaths[static_cast<std::size_t>(m_ModelIndex - 1)]);
        return false;
    }
    m_Appearance.SetTextureOverride(static_cast<std::size_t>(materialIndex), m_Texture);

    if (!StageBuildingCollisionLoader::Load(m_ModelIndex, m_CollisionShapes, error)) return false;
    for (const StageBuildingCollisionShape& shape : m_CollisionShapes)
    {
        Collider collider;
        collider.kind = ColliderKind::Stage;
        collider.type = (shape.Type == StageBuildingCollisionShape::Kind::Ramp) ? ColliderType::Ramp : ColliderType::OBB;
        AddCollider(std::move(collider));
    }
    UpdateCollision();
    return true;
}

void StageBuilding::SetTransform(const Transform& transform)
{
    ObjectBase::SetTransform(transform);
    UpdateCollision();
}

void StageBuilding::UpdateCollision()
{
    // コライダーは Initialize で m_CollisionShapes と同じ順に追加してある。読み込み前は形状がないので何もしない。
    // 建物は自分では動かないため、位置が変わる SetTransform のときだけ作り直す。
    // 形状ごとの回転は鉛直軸だけを足すため、建物自体は Y 軸回転だけで置く前提。
    const Transform& transform = GetTransform();
    const Matrix world = transform.GetWorldMatrix();
    const Vector3 scale = transform.GetScale();
    std::vector<Collider>& colliders = GetColliders();
    for (std::size_t i = 0; i < m_CollisionShapes.size(); ++i)
    {
        const StageBuildingCollisionShape& shape = m_CollisionShapes[i];
        if (shape.Type == StageBuildingCollisionShape::Kind::Ramp)
        {
            colliders[i].ramp = SetRamp(Vector3::Transform(shape.Position, world), transform.GetRotation().y + shape.Yaw,
                shape.Width * scale.x, shape.Height * scale.y, shape.BottomLength * scale.z, shape.TopLength * scale.z,
                shape.TopPosition);
            continue;
        }
        const Vector3 center = (shape.Bounds.Min + shape.Bounds.Max) * 0.5f;
        const Vector3 size = (shape.Bounds.Max - shape.Bounds.Min) * scale;
        colliders[i].obb = SetOBB(transform.GetRotation() + Vector3(0.0f, shape.Yaw, 0.0f),
            Vector3::Transform(center, world), size.x, size.y, size.z);
    }
}

void StageBuilding::Draw()
{
    if (!m_Model || !m_Shader) return;
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    m_Shader->SetGpu();
    renderer->BindToonForDraw();
    renderer->BindObjectAlphaDither(m_CameraInteraction.GetSettings(), m_CameraInteraction.GetOpacity());
    m_Model->Draw(GetTransform().GetWorldMatrix(), m_Appearance, true);
}

void StageBuilding::DrawShadow()
{
    if (!m_Model || !m_ShadowShader || !m_Texture) return;
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;
    ID3D11DeviceContext* context = renderer->GetContext();
    if (!context) return;

    Microsoft::WRL::ComPtr<ID3D11PixelShader> previousShader;
    context->PSGetShader(previousShader.GetAddressOf(), nullptr, nullptr);
    renderer->SetCullMode(D3D11_CULL_FRONT);
    renderer->SetTextureAddressMode(Renderer::TextureAddressMode::Wrap);
    m_ShadowShader->SetGpu();
    m_Texture->SetGpu();
    m_Model->DrawGeometry(GetTransform().GetWorldMatrix());
    context->PSSetShader(previousShader.Get(), nullptr, 0);
}
