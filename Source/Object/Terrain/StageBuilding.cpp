#include "Object/Terrain/StageBuilding.h"

#include "Graphics/Model/ModelRenderer.h"

#include <array>
#include <utility>

#include "Graphics/Device/Renderer.h"
#include "Graphics/Material/Shader.h"
#include "Graphics/Material/Texture.h"
#include "Graphics/Model/PlatformAtlasSettings.h"
#include "Graphics/Model/StaticModel.h"
#include "Object/Terrain/StageBuildingCollisionLoader.h"
#include "Resource/ResourceManager.h"

using namespace DirectX::SimpleMath;

StageBuilding::StageBuilding(int modelIndex) : m_ModelIndex(modelIndex) {}

namespace
{
    constexpr std::array<const char*, StageBuilding::kModelCount> kModelPaths =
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
        "assets/model/buildings/building_12_tower.obj",
        "assets/model/buildings/building_13_tower.obj",
        "assets/model/buildings/building_14_tower.obj",
    };
}

// ===== 準備 =====

std::shared_ptr<const StaticModel> StageBuilding::LoadModel(int modelIndex, std::string& error)
{
    if (modelIndex < 1 || modelIndex > kModelCount)
    {
        error = "Building model index must be 1 to " + std::to_string(kModelCount) + ".";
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

bool StageBuilding::Initialize(std::string& error, bool isCollisionEnabled)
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

    m_Texture = resources->LoadTexture(PlatformAtlasSettings::kTexturePath, error);
    if (!m_Texture) return false;

    if (!m_Dust.Initialize(error)) return false;

    // 元の素材には MTL がないため、OBJ の材質に同梱の画像を割り当てる。
    const int materialIndex = m_Model->FindMaterialIndex("mat0");
    if (materialIndex < 0)
    {
        error = "Building model is missing the mat0 material: " + std::string(kModelPaths[static_cast<std::size_t>(m_ModelIndex - 1)]);
        return false;
    }
    m_Appearance.SetTextureOverride(static_cast<std::size_t>(materialIndex), m_Texture);

    if (!isCollisionEnabled) return true;
    if (!StageBuildingCollisionLoader::Load(m_ModelIndex, m_CollisionShapes, error)) return false;
    for (const StageBuildingCollisionShape& shape : m_CollisionShapes)
    {
        Collider collider;
        collider.type = ColliderType::Stage;
        collider.shape = (shape.Type == StageBuildingCollisionShape::Kind::Box) ? ColliderShape::OBB : ColliderShape::Ramp;
        AddCollider(std::move(collider));
    }
    UpdateCollision();
    return true;
}

void StageBuilding::OnTransformApplied()
{
    UpdateCollision();
}

void StageBuilding::UpdateBuriedColliders(std::span<const HeightfieldCollider> grounds)
{
    for (Collider& collider : GetColliders())
    {
        const bool isBuried = (collider.shape == ColliderShape::Ramp) ? IsBelowHeightfields(collider.ramp.Vertices, grounds) :
            IsBelowHeightfields(GetCornersOBB(collider.obb), grounds);
        collider.IsEnabled = !isBuried;
    }
}

// ===== 毎フレーム =====

#if defined(_DEBUG)
bool StageBuilding::GetEditorModelBounds(BoundingBoxAABB& outBounds, Matrix& outWorld) const
{
    if (!m_Model) return false;
    const Vector3 halfSize = m_Model->GetLocalSize() * 0.5f;
    const Vector3 center = m_Model->GetLocalCenter();
    outBounds = {center - halfSize, center + halfSize};
    outWorld = GetWorldMatrix();
    return true;
}
#endif

void StageBuilding::Draw()
{
    if (!m_Model || !m_Shader) return;
    ModelDrawSettings settings = ModelRenderer::GetObjectDrawSettings(
        m_CameraInteraction.GetSettings(), m_CameraInteraction.GetOpacity());
    settings.IsTextureColorUsed = true;
    const std::shared_ptr<Renderer> renderer = Renderer::GetInstance();
    if (!renderer) return;

    // 屋根や段の上にも地面の攻撃予告を映す。垂直な壁は攻撃予告の shader が向きで除く。
    renderer->SetStencilReference(Renderer::kStencilGroundDecalReceiver);
    m_Dust.Bind();
    ModelRenderer::Draw(*m_Model, *m_Shader, GetWorldMatrix(), m_Appearance, settings);
    renderer->SetStencilReference(0);
}

void StageBuilding::DrawShadow()
{
    if (!m_Model || !m_ShadowShader || !m_Texture) return;
    ModelRenderer::DrawShadow(*m_Model, *m_ShadowShader, GetWorldMatrix(), *m_Texture);
}

// ===== 細部 =====

void StageBuilding::UpdateCollision()
{
    if (m_CollisionShapes.empty()) return;

    // コライダーは Initialize で m_CollisionShapes と同じ順に追加してある。
    // 建物は自分では動かないため、位置が変わる SetTransform のときだけ作り直す。
    const Transform transform = GetWorldTransform();
    const Matrix world = transform.GetMatrix();
    const Vector3& rotation = transform.GetRotation();
    const Matrix buildingRotation = Matrix::CreateFromYawPitchRoll(rotation.y, rotation.x, rotation.z);
    const Vector3 scale = transform.GetScale();
    std::vector<Collider>& colliders = GetColliders();
    for (std::size_t i = 0; i < m_CollisionShapes.size(); ++i)
    {
        const StageBuildingCollisionShape& shape = m_CollisionShapes[i];
        // 前の位置での埋没判定は使えない。呼び出し側が UpdateBuriedColliders で判定し直すまでは当たりを残す。
        colliders[i].IsEnabled = true;
        // 形状の Y 軸回転を先に適用し、その後で建物全体を回す。
        const Matrix shapeRotation = Matrix::CreateRotationY(shape.Yaw) * buildingRotation;
        if (shape.Type == StageBuildingCollisionShape::Kind::Frustum)
        {
            colliders[i].ramp = SetFrustum(Vector3::Transform(shape.Position, world), shapeRotation,
                shape.Width * scale.x, shape.Height * scale.y, shape.BottomLength * scale.z,
                shape.TopWidth * scale.x, shape.TopLength * scale.z);
            continue;
        }
        if (shape.Type == StageBuildingCollisionShape::Kind::Ramp)
        {
            colliders[i].ramp = SetRamp(Vector3::Transform(shape.Position, world), shapeRotation,
                shape.Width * scale.x, shape.Height * scale.y, shape.BottomLength * scale.z, shape.TopLength * scale.z,
                shape.TopPosition);
            continue;
        }
        const Vector3 center = (shape.Bounds.Min + shape.Bounds.Max) * 0.5f;
        const Vector3 size = (shape.Bounds.Max - shape.Bounds.Min) * scale;
        colliders[i].obb = SetOBB(shapeRotation,
            Vector3::Transform(center, world), size.x, size.y, size.z);
    }
}
