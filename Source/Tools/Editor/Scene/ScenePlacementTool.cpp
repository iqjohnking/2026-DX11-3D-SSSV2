#include "Tools/Editor/Scene/ScenePlacementTool.h"

#include <cmath>
#include <limits>
#include <memory>

#include <imgui.h>
#include <imgui_internal.h>

#include "Camera/Camera.h"
#include "Collision/Collider.h"
#include "Graphics/Model/StaticModel.h"
#include "Input/InputActions.h"
#include "Object/ObjectBase.h"
#include "Object/Terrain/StageBuilding.h"
#include "Scene/Definition/SceneDefinitionApplier.h"
#include "Tools/Debug/Gizmos/GizmoDrawer.h"
#include "Tools/Editor/Scene/SceneEditor.h"

using namespace DirectX::SimpleMath;

namespace
{
    std::shared_ptr<const StaticModel> GetBuildingModel(const SceneObjectDefinition& object)
    {
        if (object.Type != SceneObjectType::StageBuilding) return nullptr;
        std::string error;
        return StageBuilding::LoadModel(object.BuildingIndex, error);
    }

    float GetBaseOffset(const SceneObjectDefinition& object)
    {
        if (const std::shared_ptr<const StaticModel> model = GetBuildingModel(object))
        {
            const float bottom = model->GetLocalCenter().y - model->GetLocalSize().y * 0.5f;
            return -bottom * object.InitialTransform.GetScale().y;
        }
        if (object.Type == SceneObjectType::StagePlatform || object.Type == SceneObjectType::StageCylinder ||
            object.Type == SceneObjectType::Goal)
        {
            return object.Size.y * object.InitialTransform.GetScale().y * 0.5f;
        }
        return 0.0f;
    }

    Collider MakePreviewCollider(const SceneObjectDefinition& object)
    {
        const Transform& transform = object.InitialTransform;
        const Vector3 position = transform.GetPosition();
        const Vector3 scale = transform.GetScale();
        const Vector3 size = object.Size * scale;
        Collider collider;
        switch (object.Type)
        {
        case SceneObjectType::StageGround:
        {
            collider.type = ColliderType::Quad;
            const Matrix world = transform.GetWorldMatrix();
            const float halfWidth = object.Size.x * 0.5f;
            const float halfDepth = object.Size.z * 0.5f;
            collider.quad.Corners = {Vector3::Transform({-halfWidth, 0.0f, -halfDepth}, world),
                Vector3::Transform({halfWidth, 0.0f, -halfDepth}, world),
                Vector3::Transform({halfWidth, 0.0f, halfDepth}, world),
                Vector3::Transform({-halfWidth, 0.0f, halfDepth}, world)};
            break;
        }
        case SceneObjectType::StagePlatform:
        case SceneObjectType::Goal:
            collider.type = ColliderType::OBB;
            collider.obb = SetOBB(transform.GetRotation(), position, size.x, size.y, size.z);
            break;
        case SceneObjectType::StageRamp:
            collider.type = ColliderType::Ramp;
            collider.ramp = SetRamp(position, transform.GetRotation().y, size.x, size.y,
                object.BottomLength * scale.z, object.TopLength * scale.z, object.TopPosition);
            break;
        case SceneObjectType::StageCylinder:
            collider.type = ColliderType::Cylinder;
            collider.cylinder = {position, object.Radius * scale.x, size.y};
            break;
        case SceneObjectType::StageBuilding:
        {
            if (const std::shared_ptr<const StaticModel> model = GetBuildingModel(object))
            {
                const Vector3 halfSize = model->GetLocalSize() * 0.5f;
                const Vector3 center = model->GetLocalCenter();
                const BoundingBoxAABB bounds{center - halfSize, center + halfSize};
                collider.type = ColliderType::OBB;
                collider.obb = SetOBBFromAABB(bounds, position, transform.GetRotation(), scale);
            }
            break;
        }
        case SceneObjectType::Lucian:
        case SceneObjectType::EnemyRobot:
        case SceneObjectType::EnemyRobotRanged:
            break;
        }
        return collider;
    }

    bool IntersectCollider(const Segment& ray, const Collider& collider, float& hitT)
    {
        switch (collider.type)
        {
        case ColliderType::Quad: return CollisionSegmentQuad(ray, collider.quad.Corners.data(), &hitT);
        case ColliderType::OBB: return CollisionSegmentOBB(ray, collider.obb, &hitT);
        case ColliderType::AABB: return CollisionSegmentAABB(ray, collider.aabb, &hitT);
        case ColliderType::Cylinder: return CollisionSegmentCylinder(ray, collider.cylinder, &hitT);
        case ColliderType::Ramp: return CollisionSegmentRamp(ray, collider.ramp, &hitT);
        case ColliderType::Sphere: return CollisionSegmentSphere(ray, collider.sphere, &hitT);
        case ColliderType::Capsule: return CollisionSegmentCapsule(ray, collider.capsule, &hitT);
        default: return false;
        }
    }
}

void ScenePlacementTool::Reset()
{
    m_Operation = Operation::Select;
    m_MovingId.clear();
}

void ScenePlacementTool::BeginPlacement(SceneObjectType type, int buildingIndex)
{
    if (type == SceneObjectType::Lucian) return;

    m_Template = SceneEditor::CreateObjectDefinition(type, buildingIndex);
    m_Operation = Operation::Place;
}

Vector3 ScenePlacementTool::SnapPosition(Vector3 position) const
{
    position.x = std::round(position.x / m_GridSpacing) * m_GridSpacing;
    position.z = std::round(position.z / m_GridSpacing) * m_GridSpacing;
    return position;
}

void ScenePlacementTool::DrawControls(SceneEditor& editor)
{
    bool isSimulationEnabled = editor.IsSimulationEnabled();
    if (ImGui::Checkbox("Simulate world", &isSimulationEnabled))
    {
        editor.SetSimulationEnabled(isSimulationEnabled);
    }
    ImGui::SetItemTooltip("F5: pause / resume the world");
    ImGui::SameLine();
    ImGui::BeginDisabled(isSimulationEnabled);
    if (ImGui::Button("Step frame"))
    {
        editor.RequestStep();
    }
    ImGui::EndDisabled();
    ImGui::SetItemTooltip("F6: advance the paused world by one frame (1/60 s)");
    ImGui::TextDisabled("WASD / left stick move; Q/E / LT/RT height");
    ImGui::TextDisabled("Hold RMB / IJKL / right stick to look");
    ImGui::Checkbox("Show placement grid", &m_IsGridVisible);
    ImGui::SameLine();
    ImGui::Checkbox("Snap XZ", &m_IsSnapEnabled);
    ImGui::DragFloat("Grid spacing", &m_GridSpacing, 0.1f, 0.1f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::DragFloat("Placement base Y", &m_BaseHeight, 0.1f, -10000.0f, 10000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    const EditorSelection& selection = editor.GetSelection();
    const SceneObjectDefinition* found = (selection.Type == EditorSelection::Kind::Object) ?
        editor.GetDefinition().FindObject(selection.Id) : nullptr;
    const std::optional<SceneObjectDefinition> snapshot = found ? std::optional<SceneObjectDefinition>(*found) : std::nullopt;
    const SceneObjectDefinition* selected = snapshot.has_value() ? &snapshot.value() : nullptr;
    ImGui::BeginDisabled(!selected);
    if (ImGui::Button("Move selected with mouse") && selected)
    {
        m_MovingId = selected->Id;
        m_BaseHeight = selected->InitialTransform.GetPosition().y - GetBaseOffset(*selected);
        m_Operation = Operation::Move;
    }
    if (ImGui::Button("Use selected height") && selected)
    {
        m_BaseHeight = selected->InitialTransform.GetPosition().y - GetBaseOffset(*selected);
    }
    ImGui::SameLine();
    if (ImGui::Button("Snap selected XZ") && selected)
    {
        SceneObjectDefinition object = *selected;
        object.InitialTransform.SetPosition(SnapPosition(object.InitialTransform.GetPosition()));
        std::string error;
        editor.UpdateObject(object, error);
        editor.SetMessage(error);
    }
    ImGui::EndDisabled();
    ImGui::BeginDisabled(!selected || selected->Type == SceneObjectType::Lucian);
    if (ImGui::Button("Place copies of selected") && selected && selected->Type != SceneObjectType::Lucian)
    {
        m_Template = *selected;
        m_BaseHeight = selected->InitialTransform.GetPosition().y - GetBaseOffset(*selected);
        m_Operation = Operation::Place;
    }
    ImGui::EndDisabled();
    if (ImGui::Button("Select objects / cancel placement"))
    {
        Reset();
    }
    ImGui::TextWrapped("Placement uses this horizontal plane, not the surface under the cursor. "
        "Snap aligns object origins; dimensions and origins determine seams. Preview is wireframe (characters: cross).");
}

void ScenePlacementTool::UpdateAndDraw(SceneEditor& editor, const SceneDefinitionApplier& objects,
    const Camera& camera, const InputActions& input, float width, float height, bool isUiVisible)
{
    if (width <= 0.0f || height <= 0.0f || !editor.HasDefinition()) return;

    const GizmoDrawer drawer(camera, width, height);
    if (m_IsGridVisible)
    {
        constexpr int kHalfGridLines = 20;
        const Vector3 center = camera.GetTarget();
        const float centerX = std::round(center.x / m_GridSpacing) * m_GridSpacing;
        const float centerZ = std::round(center.z / m_GridSpacing) * m_GridSpacing;
        const float extent = kHalfGridLines * m_GridSpacing;
        for (int index = -kHalfGridLines; index <= kHalfGridLines; ++index)
        {
            const float x = centerX + index * m_GridSpacing;
            const float z = centerZ + index * m_GridSpacing;
            drawer.DrawLine({x, m_BaseHeight, centerZ - extent}, {x, m_BaseHeight, centerZ + extent}, IM_COL32(130, 160, 180, 95), 1.0f);
            drawer.DrawLine({centerX - extent, m_BaseHeight, z}, {centerX + extent, m_BaseHeight, z}, IM_COL32(130, 160, 180, 95), 1.0f);
        }
    }
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    if (!viewport) return;

    const char* operation = "MOVE";
    const char* confirmHint = "LMB drop";
    if (m_Operation == Operation::Select)
    {
        operation = "SELECT";
        confirmHint = "LMB select";
    }
    else if (m_Operation == Operation::Place)
    {
        operation = "PLACE";
        confirmHint = "LMB place";
    }
    const bool isSimulationEnabled = editor.IsSimulationEnabled();
    // 入力もフォーカスも受けない窓にし、場面のクリック・右ドラッグ・カーソル計算へ影響させない。
    constexpr ImGuiWindowFlags kStatusFlags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoDocking |
        ImGuiWindowFlags_NoInputs;
    ImGui::SetNextWindowPos({viewport->WorkPos.x + viewport->WorkSize.x * 0.5f, viewport->WorkPos.y + 8.0f},
        ImGuiCond_Always, {0.5f, 0.0f});
    ImGui::SetNextWindowBgAlpha(0.55f);
    if (ImGui::Begin("EDITOR (F1)###SceneEditorStatus", nullptr, kStatusFlags))
    {
        // 以前の前面描画と同じく、F3 のドック窓より手前に表示する。
        ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
        ImGui::Text("%s | %s", isSimulationEnabled ? "SIMULATING" : "PAUSED", operation);
        ImGui::Text("%s | RMB / IJKL / right stick look | F3 tools", confirmHint);
    }
    ImGui::End();

    const ImGuiIO& io = ImGui::GetIO();
    if ((isUiVisible && io.WantCaptureMouse) || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) ||
        input.IsDown(InputAction::CameraLookDrag)) return;

    const ImVec2 mouse = ImGui::GetMousePos();
    const float x = mouse.x - viewport->Pos.x;
    const float y = mouse.y - viewport->Pos.y;
    if (x < 0.0f || x >= width || y < 0.0f || y >= height) return;

    const Matrix viewProjection = camera.GetViewMatrix() * camera.GetProjectionMatrix(width / height);
    const Matrix inverse = viewProjection.Invert();
    const Vector3 nearPoint = Vector3::Transform({2.0f * x / width - 1.0f, 1.0f - 2.0f * y / height, 0.0f}, inverse);
    const Vector3 farPoint = Vector3::Transform({2.0f * x / width - 1.0f, 1.0f - 2.0f * y / height, 1.0f}, inverse);
    const Segment ray{nearPoint, farPoint};
    if (m_Operation == Operation::Select)
    {
        if (!input.IsPressed(InputAction::EditorSelect)) return;

        float nearest = std::numeric_limits<float>::max();
        std::string selectedId;
        for (const SceneObjectDefinition& definition : editor.GetDefinition().Objects)
        {
            const std::shared_ptr<ObjectBase> object = objects.FindObject(definition.Id);
            if (!object || !object->IsActive()) continue;

            for (const Collider& collider : object->GetColliders())
            {
                if (!collider.IsEnabled || collider.kind == ColliderKind::Attack || collider.kind == ColliderKind::Hurt) continue;

                float hitT = 1.0f;
                if (IntersectCollider(ray, collider, hitT) && hitT < nearest)
                {
                    nearest = hitT;
                    selectedId = definition.Id;
                }
            }
        }
        if (!selectedId.empty())
        {
            editor.Select(EditorSelection::Kind::Object, selectedId);
        }
        return;
    }

    SceneObjectDefinition preview = m_Template;
    if (m_Operation == Operation::Move)
    {
        const SceneObjectDefinition* moving = editor.GetDefinition().FindObject(m_MovingId);
        if (!moving)
        {
            Reset();
            return;
        }
        preview = *moving;
    }
    Vector3 intersection;
    const CollisionPlane plane{{0.0f, m_BaseHeight, 0.0f}, Vector3::Up};
    if (!CollisionSegmentPlane(ray, plane, &intersection)) return;

    Vector3 position = m_IsSnapEnabled ? SnapPosition(intersection) : intersection;
    position.y = m_BaseHeight + GetBaseOffset(preview);
    preview.InitialTransform.SetPosition(position);
    const Collider collider = MakePreviewCollider(preview);
    drawer.DrawCollider(collider, IM_COL32(80, 240, 190, 255));
    drawer.DrawCross(position, m_GridSpacing * 0.15f, IM_COL32(80, 240, 190, 255));
    if (!input.IsPressed(InputAction::EditorSelect)) return;

    std::string error;
    if (m_Operation == Operation::Place)
    {
        editor.PlaceObject(preview, error);
    }
    else if (editor.UpdateObject(preview, error))
    {
        Reset();
    }
    editor.SetMessage(error);
}
