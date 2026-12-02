#include "Tools/Editor/Scene/ScenePlacementTool.h"

#include <algorithm>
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
#include "Tools/Debug/Gizmos/CollisionDebugDrawer.h"
#include "Tools/Debug/Gizmos/GizmoDrawer.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/Editor/Scene/SceneViewportPointer.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr float kHeightHandleLength = 1.25f;
    constexpr float kHandlePickRadius = 10.0f;
    constexpr std::uint32_t kPreviewColor = IM_COL32(80, 240, 190, 255);
    constexpr std::uint32_t kHeightHandleColor = IM_COL32(110, 240, 110, 255);

    const StageAreaDefinition* FindAreaAtCursor(const SceneDefinition& definition, const Camera& camera,
        const Segment& ray, const Vector2& cursor, float width, float height)
    {
        constexpr float kEdgePickRadius = 6.0f;
        const Matrix view = camera.GetViewMatrix();
        const Matrix projection = camera.GetProjectionMatrix(width / height);
        const Matrix viewProjection = view * projection;
        DirectX::BoundingFrustum viewFrustum;
        DirectX::BoundingFrustum::CreateFromMatrix(viewFrustum, projection);

        const StageAreaDefinition* nearestEdgeArea = nullptr;
        const StageAreaDefinition* nearestVolumeArea = nullptr;
        float nearestEdgeDistanceSquared = kEdgePickRadius * kEdgePickRadius;
        float nearestHitT = std::numeric_limits<float>::max();
        const Segment reverseRay{ray.EndPoint, ray.StartPoint};
        for (const StageAreaDefinition& area : definition.StageAreas)
        {
            // ワイヤーの近くでは、描画と同じ辺を優先する。
            Collider collider;
            collider.type = ColliderType::AABB;
            collider.aabb = area.Bounds;
            for (const CollisionDebugLine& line : CollisionDebugDrawer::BuildLines(collider, viewFrustum, view))
            {
                Vector2 start;
                Vector2 end;
                if (!CollisionDebugDrawer::ProjectLine(line, viewProjection, width, height, start, end))
                {
                    continue;
                }

                const Vector2 edge = end - start;
                const float lengthSquared = edge.LengthSquared();
                Vector2 closest = start;
                if (lengthSquared > 0.0f)
                {
                    const float t = std::clamp((cursor - start).Dot(edge) / lengthSquared, 0.0f, 1.0f);
                    closest += edge * t;
                }
                const float distanceSquared = (cursor - closest).LengthSquared();
                if (distanceSquared < nearestEdgeDistanceSquared)
                {
                    nearestEdgeDistanceSquared = distanceSquared;
                    nearestEdgeArea = &area;
                }
            }

            float hitT = 1.0f;
            if (!CollisionSegmentAABB(ray, area.Bounds, &hitT))
            {
                continue;
            }
            // 始点が範囲内の場合は出口を使う。終点も範囲内なら候補に残す。
            if (hitT == 0.0f)
            {
                float reverseHitT = 0.0f;
                if (CollisionSegmentAABB(reverseRay, area.Bounds, &reverseHitT))
                {
                    hitT = 1.0f - reverseHitT;
                }
            }
            if (hitT < nearestHitT)
            {
                nearestHitT = hitT;
                nearestVolumeArea = &area;
            }
        }

        if (nearestEdgeArea)
        {
            return nearestEdgeArea;
        }
        return nearestVolumeArea;
    }

    std::string FindObjectAtCursor(const SceneDefinition& definition, const SceneDefinitionApplier& objects,
        const Segment& ray)
    {
        float nearest = std::numeric_limits<float>::max();
        std::string selectedId;
        for (const SceneObjectDefinition& entry : definition.Objects)
        {
            const std::shared_ptr<ObjectBase> object = objects.FindObject(entry.Id);
            if (!object || !object->IsActive()) continue;

            for (const Collider& collider : object->GetColliders())
            {
                if (!collider.IsEnabled || collider.kind == ColliderKind::Attack || collider.kind == ColliderKind::Hurt) continue;

                float hitT = 1.0f;
                if (IntersectSegment(ray, collider, hitT) && hitT < nearest)
                {
                    nearest = hitT;
                    selectedId = entry.Id;
                }
            }
        }
        return selectedId;
    }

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
            const Matrix world = object.InitialTransform.GetWorldMatrix();
            const Vector3 halfSize = model->GetLocalSize() * 0.5f;
            const float centerY = Vector3::TransformNormal(model->GetLocalCenter(), world).y;
            const float halfHeight = std::abs(world._12) * halfSize.x + std::abs(world._22) * halfSize.y +
                std::abs(world._32) * halfSize.z;
            return halfHeight - centerY;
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
}

void ScenePlacementTool::Reset()
{
    m_Operation = Operation::Select;
    m_MovingId.clear();
    m_ObjectDrag.reset();
    m_RailCornerTool.Reset();
}

void ScenePlacementTool::BeginPlacement(SceneObjectType type, int buildingIndex)
{
    if (type == SceneObjectType::Lucian) return;

    Reset();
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
    if (ImGui::TreeNode("Placement options"))
    {
        ImGui::DragFloat("Grid spacing", &m_GridSpacing, 0.1f, 0.1f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::DragFloat("Placement base Y", &m_BaseHeight, 0.1f, -10000.0f, 10000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::TextWrapped("Placement uses this horizontal plane, not the surface under the cursor. "
            "Snap aligns object origins; dimensions and origins determine seams. Preview is wireframe (characters: cross).");
        ImGui::TreePop();
    }
    const EditorSelection& selection = editor.GetSelection();
    const SceneObjectDefinition* found = (selection.Type == EditorSelection::Kind::Object) ?
        editor.GetDefinition().FindObject(selection.Id) : nullptr;
    const std::optional<SceneObjectDefinition> snapshot = found ? std::optional<SceneObjectDefinition>(*found) : std::nullopt;
    const SceneObjectDefinition* selected = snapshot.has_value() ? &snapshot.value() : nullptr;
    ImGui::BeginDisabled(!selected);
    if (ImGui::Button("Move selected with mouse") && selected)
    {
        Reset();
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
        Reset();
        m_Template = *selected;
        m_BaseHeight = selected->InitialTransform.GetPosition().y - GetBaseOffset(*selected);
        m_Operation = Operation::Place;
    }
    ImGui::EndDisabled();
    if (ImGui::Button("Return to selection"))
    {
        Reset();
    }
}

const char* ScenePlacementTool::GetOperationName() const
{
    if (m_ObjectDrag) return "DRAG OBJECT";
    if (m_RailCornerTool.IsActive()) return "ROUND RAIL";
    switch (m_Operation)
    {
    case Operation::Select: return "SELECT";
    case Operation::Place: return "PLACE";
    case Operation::Move: break;
    }
    return "MOVE";
}

const char* ScenePlacementTool::GetClickHint() const
{
    if (m_ObjectDrag) return "Release LMB: apply / Esc: cancel";
    if (m_RailCornerTool.IsActive()) return "Drag In / Out; Apply in Inspector";
    switch (m_Operation)
    {
    case Operation::Select:
    {
        const char* hint = m_IsAreaSelectionEnabled ? "LMB: select area" : "LMB: select or drag object / Y handle: height";
        return hint;
    }
    case Operation::Place: return "LMB: place";
    case Operation::Move: break;
    }
    return "LMB: drop";
}

void ScenePlacementTool::UpdateAndDraw(SceneEditor& editor, const SceneDefinitionApplier& objects,
    const Camera& camera, const InputActions& input, float width, float height)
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

    const ImGuiIO& io = ImGui::GetIO();
    const bool isViewportBlocked = io.AppFocusLost || io.WantCaptureMouse ||
        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || input.IsDown(InputAction::CameraLookDrag);
    if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Escape, false) && IsPlacingOrMoving())
    {
        Reset();
        return;
    }

    const ImVec2 mouse = ImGui::GetMousePos();
    const float x = mouse.x - viewport->Pos.x - (viewport->Size.x - width) * 0.5f;
    const float y = mouse.y - viewport->Pos.y - (viewport->Size.y - height) * 0.5f;
    const bool isPointerAvailable = !isViewportBlocked && x >= 0.0f && x < width && y >= 0.0f && y < height;
    std::optional<SceneViewportPointer> pointer;
    if (isPointerAvailable)
    {
        const Matrix viewProjection = camera.GetViewMatrix() * camera.GetProjectionMatrix(width / height);
        const Matrix inverse = viewProjection.Invert();
        const Vector3 nearPoint = Vector3::Transform({2.0f * x / width - 1.0f, 1.0f - 2.0f * y / height, 0.0f}, inverse);
        const Vector3 farPoint = Vector3::Transform({2.0f * x / width - 1.0f, 1.0f - 2.0f * y / height, 1.0f}, inverse);
        pointer = SceneViewportPointer{{nearPoint, farPoint}, {x, y}, viewProjection, width, height};
    }

    if (m_RailCornerTool.IsActive())
    {
        m_RailCornerTool.UpdateAndDraw(editor, drawer, pointer ? &*pointer : nullptr,
            input.IsPressed(InputAction::EditorSelect), ImGui::IsMouseReleased(ImGuiMouseButton_Left));
        return;
    }
    if (m_Operation == Operation::Select)
    {
        UpdateSelection(editor, objects, camera, drawer, pointer ? &*pointer : nullptr, input);
        return;
    }
    if (!pointer) return;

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
    const std::optional<Vector3> intersection = pointer->GetPlanePoint(m_BaseHeight);
    if (!intersection) return;

    Vector3 position = m_IsSnapEnabled ? SnapPosition(*intersection) : *intersection;
    position.y = m_BaseHeight + GetBaseOffset(preview);
    preview.InitialTransform.SetPosition(position);
    const Collider collider = MakePreviewCollider(preview);
    drawer.DrawCollider(collider, kPreviewColor);
    drawer.DrawCross(position, m_GridSpacing * 0.15f, kPreviewColor);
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

void ScenePlacementTool::UpdateSelection(SceneEditor& editor, const SceneDefinitionApplier& objects, const Camera& camera,
    const GizmoDrawer& drawer, const SceneViewportPointer* pointer, const InputActions& input)
{
    if (m_ObjectDrag)
    {
        const bool isReleased = ImGui::IsMouseReleased(ImGuiMouseButton_Left);
        const bool isDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);
        if (pointer && (isDown || isReleased) && ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left))
        {
            UpdateObjectDrag(editor, drawer, *pointer, isReleased);
        }
        else if (!pointer || !isDown)
        {
            m_ObjectDrag.reset();
        }
        return;
    }

    const bool isPressed = pointer && input.IsPressed(InputAction::EditorSelect);
    if (m_IsAreaSelectionEnabled)
    {
        if (isPressed)
        {
            if (const StageAreaDefinition* area = FindAreaAtCursor(editor.GetDefinition(), camera, pointer->Ray,
                pointer->Cursor, pointer->Width, pointer->Height))
            {
                editor.Select(EditorSelection::Kind::Area, area->Id);
            }
        }
        return;
    }

    const EditorSelection& selection = editor.GetSelection();
    const SceneDefinition& definition = editor.GetDefinition();
    const SceneObjectDefinition* selected = selection.Type == EditorSelection::Kind::Object ?
        definition.FindObject(selection.Id) : nullptr;
    if (selected)
    {
        const Vector3& origin = selected->InitialTransform.GetPosition();
        const Vector3 handle = origin + Vector3::Up * kHeightHandleLength;
        drawer.DrawLine(origin, handle, kHeightHandleColor);
        drawer.DrawLabel(handle, "Y", kHeightHandleColor);
        if (isPressed && pointer->IsNear(handle, kHandlePickRadius))
        {
            BeginObjectDrag(*selected, *pointer, DragConstraint::Height);
            return;
        }
    }
    if (!isPressed) return;

    const std::string id = FindObjectAtCursor(definition, objects, pointer->Ray);
    if (id.empty()) return;
    if (const SceneObjectDefinition* object = definition.FindObject(id))
    {
        editor.Select(EditorSelection::Kind::Object, id);
        BeginObjectDrag(*object, *pointer, DragConstraint::Ground);
    }
}

void ScenePlacementTool::BeginObjectDrag(const SceneObjectDefinition& object, const SceneViewportPointer& pointer,
    DragConstraint constraint)
{
    const Vector3 origin = object.InitialTransform.GetPosition();
    if (constraint == DragConstraint::Height)
    {
        if (const std::optional<float> distance = pointer.GetAxisDistance(origin, Vector3::Up))
        {
            m_ObjectDrag = ObjectDrag{object.Id, origin, {0.0f, *distance, 0.0f}, constraint};
        }
    }
    else if (const std::optional<Vector3> point = pointer.GetPlanePoint(origin.y))
    {
        m_ObjectDrag = ObjectDrag{object.Id, origin, *point, constraint};
    }
}

void ScenePlacementTool::UpdateObjectDrag(SceneEditor& editor, const GizmoDrawer& drawer,
    const SceneViewportPointer& pointer, bool isReleased)
{
    const ObjectDrag& drag = *m_ObjectDrag;
    const EditorSelection& selection = editor.GetSelection();
    const SceneObjectDefinition* object = editor.GetDefinition().FindObject(drag.ObjectId);
    if (!object || selection.Type != EditorSelection::Kind::Object || selection.Id != drag.ObjectId ||
        object->InitialTransform.GetPosition() != drag.Origin)
    {
        m_ObjectDrag.reset();
        return;
    }

    Vector3 position = drag.Origin;
    if (drag.Constraint == DragConstraint::Height)
    {
        if (const std::optional<float> distance = pointer.GetAxisDistance(drag.Origin, Vector3::Up))
        {
            position.y += *distance - drag.GrabPoint.y;
        }
    }
    else if (const std::optional<Vector3> point = pointer.GetPlanePoint(drag.Origin.y))
    {
        position.x += point->x - drag.GrabPoint.x;
        position.z += point->z - drag.GrabPoint.z;
        if (m_IsSnapEnabled)
        {
            position = drag.Origin + SnapPosition(position - drag.Origin);
        }
    }

    SceneObjectDefinition preview = *object;
    preview.InitialTransform.SetPosition(position);
    drawer.DrawCollider(MakePreviewCollider(preview), kPreviewColor);
    drawer.DrawCross(position, m_GridSpacing * 0.15f, kPreviewColor);
    if (drag.Constraint == DragConstraint::Height)
    {
        const Vector3 handle = position + Vector3::Up * kHeightHandleLength;
        drawer.DrawLine(position, handle, kHeightHandleColor);
        drawer.DrawLabel(handle, "Y", kHeightHandleColor);
    }
    if (!isReleased) return;

    m_ObjectDrag.reset();
    if (position != object->InitialTransform.GetPosition())
    {
        std::string error;
        editor.UpdateObject(preview, error);
        editor.SetMessage(error);
    }
}
