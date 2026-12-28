#include "Tools/Editor/Scene/ScenePlacementTool.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <utility>

#include <DirectXCollision.h>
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
#include "Tools/ImGui_SettingsBar.h"
#include "Tools/Editor/Scene/SceneViewportPointer.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr std::uint32_t kPreviewColor = IM_COL32(80, 240, 190, 255);
    constexpr float kGizmoPixels = 96.0f;
    constexpr float kAxisInner = 0.12f;
    constexpr float kAxisPickRadius = 8.0f;
    constexpr float kPlaneInner = 0.24f;
    constexpr float kPlaneOuter = 0.48f;

    struct GizmoAxis
    {
        Vector3 Direction;
        const char* Label;
        std::uint32_t Color;
    };

    struct GizmoPlane
    {
        Vector3 First;
        Vector3 Second;
        Vector3 Normal;
        const char* Label;
        std::uint32_t Color;
    };

    struct GizmoGrab
    {
        Vector3 Point;
        Vector3 Direction;
        bool IsAxis;
    };

    const std::array<GizmoAxis, 3> kAxes{{
        {Vector3::UnitX, "X", IM_COL32(255, 95, 95, 255)},
        {Vector3::UnitY, "Y", IM_COL32(105, 235, 110, 255)},
        {Vector3::UnitZ, "Z", IM_COL32(95, 160, 255, 255)},
    }};

    const std::array<GizmoPlane, 3> kPlanes{{
        {Vector3::UnitX, Vector3::UnitY, Vector3::UnitZ, "XY", IM_COL32(255, 220, 95, 255)},
        {Vector3::UnitX, Vector3::UnitZ, Vector3::UnitY, "XZ", IM_COL32(245, 135, 245, 255)},
        {Vector3::UnitY, Vector3::UnitZ, Vector3::UnitX, "YZ", IM_COL32(95, 230, 235, 255)},
    }};

    float GetGizmoLength(const Vector3& origin, const Camera& camera, float width, float height)
    {
        const Vector3 viewPosition = Vector3::Transform(origin, camera.GetViewMatrix());
        if (viewPosition.z <= 0.0f) return 0.0f;

        const Matrix projection = camera.GetProjectionMatrix(width / height);
        return 2.0f * kGizmoPixels * viewPosition.z / (projection._22 * height);
    }

    bool IsPlaneVisible(const GizmoPlane& plane, const Vector3& viewDirection)
    {
        return std::abs(viewDirection.Dot(plane.Normal)) >= 0.18f;
    }

    void DrawTranslationGizmo(const GizmoDrawer& drawer, const Vector3& origin, const Camera& camera, float length)
    {
        if (length <= 0.0f) return;

        Vector3 viewDirection = camera.GetPosition() - origin;
        viewDirection.Normalize();
        for (const GizmoPlane& plane : kPlanes)
        {
            if (!IsPlaneVisible(plane, viewDirection))
            {
                continue;
            }

            const Vector3 inner = origin + (plane.First + plane.Second) * (length * kPlaneInner);
            const Vector3 firstEdge = plane.First * (length * (kPlaneOuter - kPlaneInner));
            const Vector3 secondEdge = plane.Second * (length * (kPlaneOuter - kPlaneInner));
            drawer.DrawLine(inner, inner + firstEdge, plane.Color);
            drawer.DrawLine(inner, inner + secondEdge, plane.Color);
            drawer.DrawLine(inner + firstEdge, inner + firstEdge + secondEdge, plane.Color);
            drawer.DrawLine(inner + secondEdge, inner + firstEdge + secondEdge, plane.Color);
            drawer.DrawLabel(inner + (firstEdge + secondEdge) * 0.5f, plane.Label, plane.Color);
        }
        for (const GizmoAxis& axis : kAxes)
        {
            Vector3 side = axis.Direction.Cross(viewDirection);
            if (side.LengthSquared() < 0.01f)
            {
                continue;
            }

            side.Normalize();
            const Vector3 tip = origin + axis.Direction * length;
            const Vector3 head = tip - axis.Direction * (length * 0.16f);
            const Vector3 wing = side * (length * 0.065f);
            drawer.DrawLine(origin, tip, axis.Color, 3.0f);
            drawer.DrawLine(tip, head + wing, axis.Color, 3.0f);
            drawer.DrawLine(tip, head - wing, axis.Color, 3.0f);
            drawer.DrawLabel(tip + axis.Direction * (length * 0.14f), axis.Label, axis.Color);
        }
    }

    std::optional<GizmoGrab> FindGizmoGrab(const SceneViewportPointer& pointer, const Vector3& origin,
        const Camera& camera, float length)
    {
        if (length <= 0.0f) return std::nullopt;

        Vector3 viewDirection = camera.GetPosition() - origin;
        viewDirection.Normalize();

        std::optional<GizmoGrab> axisGrab;
        float closestAxis = kAxisPickRadius * kAxisPickRadius;
        for (const GizmoAxis& axis : kAxes)
        {
            if (axis.Direction.Cross(viewDirection).LengthSquared() < 0.01f)
            {
                continue;
            }

            Vector2 start;
            Vector2 end;
            const Vector3 inner = origin + axis.Direction * (length * kAxisInner);
            const Vector3 outer = origin + axis.Direction * (length * 1.14f);
            if (!CollisionDebugDrawer::ProjectLine({inner, outer}, pointer.ViewProjection, pointer.Width,
                pointer.Height, start, end))
            {
                continue;
            }

            const Vector2 line = end - start;
            const float lineLengthSquared = line.LengthSquared();
            if (lineLengthSquared < 1.0f)
            {
                continue;
            }

            const float t = std::clamp((pointer.Cursor - start).Dot(line) / lineLengthSquared, 0.0f, 1.0f);
            const float distanceSquared = (pointer.Cursor - (start + line * t)).LengthSquared();
            if (distanceSquared > closestAxis)
            {
                continue;
            }

            if (const std::optional<Vector3> point = pointer.GetAxisPointInView(origin, axis.Direction))
            {
                closestAxis = distanceSquared;
                axisGrab = GizmoGrab{*point, axis.Direction, true};
            }
        }
        if (axisGrab) return axisGrab;

        // 平面が重なって見えるときは、カメラ側のハンドルを選ぶ。
        std::optional<GizmoGrab> planeGrab;
        float closestPlane = std::numeric_limits<float>::max();
        for (const GizmoPlane& plane : kPlanes)
        {
            if (!IsPlaneVisible(plane, viewDirection))
            {
                continue;
            }

            const std::optional<Vector3> point = pointer.GetPlanePoint({origin, plane.Normal});
            if (!point)
            {
                continue;
            }

            const Vector3 offset = *point - origin;
            const float first = offset.Dot(plane.First) / length;
            const float second = offset.Dot(plane.Second) / length;
            if (first < kPlaneInner || first > kPlaneOuter || second < kPlaneInner || second > kPlaneOuter)
            {
                continue;
            }

            const float depth = (*point - pointer.Ray.StartPoint).LengthSquared();
            if (depth < closestPlane)
            {
                closestPlane = depth;
                planeGrab = GizmoGrab{*point, plane.Normal, false};
            }
        }
        return planeGrab;
    }

    const StageAreaDefinition* FindAreaAtCursor(const SceneDefinition& definition, const Camera& camera,
        const Segment& ray, const Vector2& cursor, float width, float height)
    {
        constexpr float kEdgePickRadius = 6.0f;
        const Matrix view = camera.GetViewMatrix();
        const Matrix projection = camera.GetProjectionMatrix(width / height);
        const Matrix viewProjection = view * projection;
        const StageAreaDefinition* nearestEdgeArea = nullptr;
        const StageAreaDefinition* nearestVolumeArea = nullptr;
        float nearestEdgeDistanceSquared = kEdgePickRadius * kEdgePickRadius;
        float nearestHitT = std::numeric_limits<float>::max();
        const Segment reverseRay{ray.EndPoint, ray.StartPoint};
        for (const StageAreaDefinition& area : definition.StageAreas)
        {
            // ワイヤーの近くでは、描画と同じ辺を優先する。
            for (const CollisionDebugLine& line : CollisionDebugDrawer::BuildLines(area.Bounds))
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

    std::shared_ptr<const StaticModel> GetBuildingModel(const SceneObjectDefinition& object)
    {
        if (object.Type != SceneObjectType::StageBuilding) return nullptr;
        std::string error;
        return StageBuilding::LoadModel(object.BuildingIndex, error);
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
            collider.shape = ColliderShape::Quad;
            const Matrix world = transform.GetMatrix();
            const float halfWidth = object.Size.x * 0.5f;
            const float halfDepth = object.Size.z * 0.5f;
            collider.quad.Corners = {Vector3::Transform({-halfWidth, 0.0f, -halfDepth}, world),
                Vector3::Transform({halfWidth, 0.0f, -halfDepth}, world),
                Vector3::Transform({halfWidth, 0.0f, halfDepth}, world),
                Vector3::Transform({-halfWidth, 0.0f, halfDepth}, world)};
            break;
        }
        case SceneObjectType::StageDoor:
        case SceneObjectType::StagePlatform:
        case SceneObjectType::Goal:
        case SceneObjectType::Checkpoint:
            collider.shape = ColliderShape::OBB;
            collider.obb = SetOBB(transform.GetRotation(), position, size.x, size.y, size.z);
            break;
        case SceneObjectType::StageRamp:
            collider.shape = ColliderShape::Ramp;
            collider.ramp = SetRamp(position,
                Matrix::CreateFromYawPitchRoll(transform.GetRotation().y, transform.GetRotation().x, transform.GetRotation().z),
                size.x, size.y,
                object.BottomLength * scale.z, object.TopLength * scale.z, object.TopPosition);
            break;
        case SceneObjectType::StageCylinder:
            collider.shape = ColliderShape::Cylinder;
            collider.cylinder = {position, object.Radius * scale.x, size.y};
            break;
        case SceneObjectType::StageBuilding:
        {
            if (const std::shared_ptr<const StaticModel> model = GetBuildingModel(object))
            {
                const Vector3 halfSize = model->GetLocalSize() * 0.5f;
                const Vector3 center = model->GetLocalCenter();
                const BoundingBoxAABB bounds{center - halfSize, center + halfSize};
                collider.shape = ColliderShape::OBB;
                collider.obb = SetOBBFromAABB(bounds, position, transform.GetRotation(), scale);
            }
            break;
        }
        case SceneObjectType::Lucian:
        case SceneObjectType::EnemyRobot:
        case SceneObjectType::EnemyRobotRanged:
        case SceneObjectType::EnemyRobotFlying:
        case SceneObjectType::EnemyRobotBoss:
            break;
        }
        return collider;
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

            // シミュレーションを止めていても、編集後の親の姿勢で選択する。
            object->SynchronizeInheritedTransform();
            bool hasSelectableCollider = false;
            for (const Collider& collider : object->GetColliders())
            {
                if (!ScenePlacementTool::IsSelectableCollider(collider)) continue;

                hasSelectableCollider = true;
                float hitT = 1.0f;
                if (IntersectSegment(ray, collider, hitT) && hitT < nearest)
                {
                    nearest = hitT;
                    selectedId = entry.Id;
                }
            }

            if (hasSelectableCollider) continue;

            const std::optional<BoundingBoxOBB> bounds = ScenePlacementTool::GetModelSelectionBounds(*object);
            if (!bounds) continue;
            float hitT = 1.0f;
            if (CollisionSegmentOBB(ray, *bounds, &hitT) && hitT < nearest)
            {
                nearest = hitT;
                selectedId = entry.Id;
            }
        }
        return selectedId;
    }

    // 原点から形の最も低い点までの高さ。傾けた形も、最低点が配置面に乗るようにする。
    float GetBaseOffset(const SceneObjectDefinition& object)
    {
        const float originY = object.InitialTransform.GetPosition().y;
        const Collider collider = MakePreviewCollider(object);
        switch (collider.shape)
        {
        case ColliderShape::OBB:
        {
            const BoundingBoxOBB& box = collider.obb;
            const float halfHeight = (std::abs(box.AxisX.y) * box.LengthX + std::abs(box.AxisY.y) * box.LengthY +
                std::abs(box.AxisZ.y) * box.LengthZ) * 0.5f;
            return originY - (box.WorldCenter.y - halfHeight);
        }
        case ColliderShape::Ramp:
        {
            float lowest = collider.ramp.Vertices.front().y;
            for (const Vector3& vertex : collider.ramp.Vertices) lowest = std::min(lowest, vertex.y);
            return originY - lowest;
        }
        case ColliderShape::Quad:
        {
            float lowest = collider.quad.Corners.front().y;
            for (const Vector3& corner : collider.quad.Corners) lowest = std::min(lowest, corner.y);
            return originY - lowest;
        }
        case ColliderShape::Cylinder: return collider.cylinder.Height * 0.5f;
        default: return 0.0f;
        }
    }
}

// ===== 開始 =====

void ScenePlacementTool::BeginPlacement(SceneObjectType type, int buildingIndex)
{
    if (type == SceneObjectType::Lucian) return;

    Reset();
    m_Template = SceneEditor::CreateObjectDefinition(type, buildingIndex);
    m_Operation = Operation::Place;
}

bool ScenePlacementTool::BeginRailCorner(const std::string& areaId, const std::string& pathId,
    const std::vector<Vector3>& points, std::size_t cornerIndex)
{
    SceneRailCornerTool corner;
    if (!corner.Begin(areaId, pathId, points, cornerIndex)) return false;

    Reset();
    m_RailCornerTool = std::move(corner);
    return true;
}

// ===== 毎フレーム =====

void ScenePlacementTool::UpdateAndDraw(SceneEditor& editor, const SceneDefinitionApplier& objects,
    const Camera& camera, const InputActions& input, float width, float height)
{
    if (width <= 0.0f || height <= 0.0f || !editor.HasDefinition()) return;

    const GizmoDrawer drawer(camera, width, height);
    for (const auto& [id, marker] : editor.GetDefinition().Markers)
    {
        constexpr ImU32 kMarkerColor = IM_COL32(255, 194, 54, 255);
        const auto world = marker.World();
        const Vector3 tip = Vector3::Transform(Vector3::Forward, world);
        drawer.DrawCross(marker.Position, 0.25f, kMarkerColor);
        drawer.DrawLine(marker.Position, tip, kMarkerColor, 3.0f);
        drawer.DrawLine(tip, Vector3::Transform({0.2f, 0.0f, -0.65f}, world), kMarkerColor, 3.0f);
        drawer.DrawLine(tip, Vector3::Transform({-0.2f, 0.0f, -0.65f}, world), kMarkerColor, 3.0f);
    }
    const float planeY = m_IsSnapY ? std::round(m_BaseHeight / m_GridSpacing) * m_GridSpacing : m_BaseHeight;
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
            drawer.DrawLine({x, planeY, centerZ - extent}, {x, planeY, centerZ + extent}, IM_COL32(130, 160, 180, 95), 1.0f);
            drawer.DrawLine({centerX - extent, planeY, z}, {centerX + extent, planeY, z}, IM_COL32(130, 160, 180, 95), 1.0f);
        }
    }
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    if (!viewport) return;

    const ImGuiIO& io = ImGui::GetIO();
    const bool isViewportBlocked = io.AppFocusLost || io.WantCaptureMouse ||
        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || input.IsDown(InputAction::CameraLookDrag);
    if (!io.WantCaptureKeyboard && ImGui::IsKeyPressed(ImGuiKey_Escape, false) && IsPlacingOrMoving())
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
        UpdateSelection(editor, objects, camera, drawer, pointer ? &*pointer : nullptr, input, width, height);
        return;
    }
    if (!pointer) return;

    // 置いた後も続けて置けるので、まだ配置中であることと抜け方をカーソルの横に出す。
    if (m_Operation == Operation::Place)
    {
        ImGui::SetTooltip("PLACE  |  Esc: exit");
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
    const std::optional<Vector3> intersection = pointer->GetPlanePoint(planeY);
    if (!intersection) return;

    const SceneDefinition& definition = editor.GetDefinition();
    SceneObjectDefinition worldPreview = preview;
    worldPreview.InitialTransform = definition.GetObjectWorldTransform(preview);
    // 配置時は底面をグリッドに合わせ、原点との距離を保つ。
    Vector3 position = SnapPosition(*intersection, m_IsSnapXZ, false);
    position.y = planeY + GetBaseOffset(worldPreview);
    worldPreview.InitialTransform.SetPosition(position);
    const Collider collider = MakePreviewCollider(worldPreview);
    drawer.DrawCollider(collider, kPreviewColor);
    drawer.DrawCross(position, m_GridSpacing * 0.15f, kPreviewColor);
    if (!input.IsPressed(InputAction::EditorSelect)) return;

    definition.SetObjectWorldPosition(preview, position);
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
    ImGui::Checkbox("Snap XZ", &m_IsSnapXZ);
    ImGui_SettingsBar::SameLineIfFits("Snap Y      ");
    ImGui::Checkbox("Snap Y", &m_IsSnapY);
    ImGui::SetItemTooltip("Snap the placement plane and vertical drag distance to the grid.");
    if (ImGui::TreeNode("Placement options"))
    {
        ImGui::DragFloat("Grid spacing", &m_GridSpacing, 0.1f, 0.1f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::DragFloat("Placement base Y", &m_BaseHeight, 0.1f, -10000.0f, 10000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::TextWrapped("Placement uses this horizontal plane, not the surface under the cursor. "
            "The base snaps to grid Y. Dragging snaps distances. Snap selected aligns the world origin.");
        ImGui::TreePop();
    }
    if (ImGui::Button("Return to selection"))
    {
        Reset();
    }
}

// 選択物だけに効く操作。物件頁の Transform の下に一列で出す。
void ScenePlacementTool::DrawSelectionControls(SceneEditor& editor)
{
    const EditorSelection& selection = editor.GetSelection();
    const SceneObjectDefinition* found = (selection.Type == EditorSelection::Kind::Object) ?
        editor.GetDefinition().FindObject(selection.Id) : nullptr;
    const std::optional<SceneObjectDefinition> snapshot = found ? std::optional<SceneObjectDefinition>(*found) : std::nullopt;
    const SceneObjectDefinition* selected = snapshot.has_value() ? &snapshot.value() : nullptr;
    const SceneDefinition& definition = editor.GetDefinition();
    SceneObjectDefinition worldSelection;
    if (selected)
    {
        worldSelection = *selected;
        worldSelection.InitialTransform = definition.GetObjectWorldTransform(*selected);
    }
    // 選択物の底面の高さ。配置面をこの高さに合わせる。
    const float selectedBaseHeight = selected ? worldSelection.InitialTransform.GetPosition().y - GetBaseOffset(worldSelection) : 0.0f;
    ImGui::BeginDisabled(!selected || !editor.IsEnabled());
    if (ImGui::Button("Move selected with mouse") && selected)
    {
        Reset();
        m_MovingId = selected->Id;
        m_BaseHeight = selectedBaseHeight;
        m_Operation = Operation::Move;
    }
    ImGui_SettingsBar::SameLineIfFits("Use selected height");
    if (ImGui::Button("Use selected height") && selected)
    {
        m_BaseHeight = selectedBaseHeight;
    }
    const bool isXZ = ImGui::Button("Snap selected XZ");
    ImGui_SettingsBar::SameLineIfFits("Snap selected Y");
    const bool isY = ImGui::Button("Snap selected Y");
    ImGui_SettingsBar::SameLineIfFits("Snap selected XYZ");
    const bool isXYZ = ImGui::Button("Snap selected XYZ");
    if (selected && (isXZ || isY || isXYZ))
    {
        SceneObjectDefinition object = *selected;
        const Vector3 origin = worldSelection.InitialTransform.GetPosition();
        definition.SetObjectWorldPosition(object, SnapPosition(origin, isXZ || isXYZ, isY || isXYZ));
        std::string error;
        editor.UpdateObject(object, error);
        editor.SetMessage(error);
    }
    ImGui::EndDisabled();
    ImGui::BeginDisabled(!selected || selected->Type == SceneObjectType::Lucian || !editor.IsEnabled());
    if (ImGui::Button("Place copies of selected") && selected && selected->Type != SceneObjectType::Lucian)
    {
        Reset();
        m_Template = *selected;
        m_BaseHeight = selectedBaseHeight;
        m_Operation = Operation::Place;
    }
    ImGui::EndDisabled();
    if (!editor.IsEnabled())
    {
        ImGui::SetItemTooltip("Press F1 to use placement tools.");
    }
}

void ScenePlacementTool::DrawRailCornerControls(SceneEditor& editor)
{
    m_RailCornerTool.DrawControls(editor);
}

// ===== 終了 =====

void ScenePlacementTool::Reset()
{
    m_Operation = Operation::Select;
    m_MovingId.clear();
    m_ObjectDrag.reset();
    m_RailCornerTool.Reset();
}

// ===== 細部 =====

Vector3 ScenePlacementTool::SnapPosition(Vector3 position, bool isSnapXZ, bool isSnapY) const
{
    if (isSnapXZ)
    {
        position.x = std::round(position.x / m_GridSpacing) * m_GridSpacing;
        position.z = std::round(position.z / m_GridSpacing) * m_GridSpacing;
    }
    if (isSnapY)
    {
        position.y = std::round(position.y / m_GridSpacing) * m_GridSpacing;
    }
    return position;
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
    case Operation::Select: return m_IsAreaSelectionEnabled ? "LMB: select area" : "LMB: select object / drag an axis or plane handle";
    case Operation::Place: return "LMB: place / Esc: exit";
    case Operation::Move: break;
    }
    return "LMB: drop / Esc: cancel";
}

const char* ScenePlacementTool::GetCancelLabel() const
{
    return (m_Operation == Operation::Place) ? "Exit placement (Esc)" : "Cancel (Esc)";
}

void ScenePlacementTool::UpdateSelection(SceneEditor& editor, const SceneDefinitionApplier& objects, const Camera& camera,
    const GizmoDrawer& drawer, const SceneViewportPointer* pointer, const InputActions& input, float width, float height)
{
    if (m_ObjectDrag)
    {
        const bool isReleased = ImGui::IsMouseReleased(ImGuiMouseButton_Left);
        const bool isDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);
        if (pointer && (isDown || isReleased) && ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left))
        {
            UpdateObjectDrag(editor, camera, drawer, *pointer, isReleased);
        }
        else
        {
            const Vector3 origin = m_ObjectDrag->Origin;
            DrawTranslationGizmo(drawer, origin, camera, GetGizmoLength(origin, camera, width, height));
            if (!pointer || !isDown)
            {
                m_ObjectDrag.reset();
            }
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
        const Vector3 origin = definition.GetObjectWorldTransform(*selected).GetPosition();
        const float length = GetGizmoLength(origin, camera, width, height);
        DrawTranslationGizmo(drawer, origin, camera, length);
        if (isPressed)
        {
            if (const std::optional<GizmoGrab> grab = FindGizmoGrab(*pointer, origin, camera, length))
            {
                m_ObjectDrag = ObjectDrag{selected->Id, origin, grab->Point, origin, grab->Direction, grab->IsAxis};
                return;
            }
        }
    }
    if (!isPressed) return;

    const std::string id = FindObjectAtCursor(definition, objects, pointer->Ray);
    if (id.empty()) return;
    editor.Select(EditorSelection::Kind::Object, id);
}

void ScenePlacementTool::UpdateObjectDrag(SceneEditor& editor, const Camera& camera, const GizmoDrawer& drawer,
    const SceneViewportPointer& pointer, bool isReleased)
{
    ObjectDrag& drag = *m_ObjectDrag;
    const EditorSelection& selection = editor.GetSelection();
    const SceneDefinition& definition = editor.GetDefinition();
    const SceneObjectDefinition* object = definition.FindObject(drag.ObjectId);
    if (!object || selection.Type != EditorSelection::Kind::Object || selection.Id != drag.ObjectId ||
        definition.GetObjectWorldTransform(*object).GetPosition() != drag.Origin)
    {
        m_ObjectDrag.reset();
        return;
    }

    const std::optional<Vector3> point = drag.IsAxis ? pointer.GetAxisPointInView(drag.Origin, drag.Direction) :
        pointer.GetPlanePoint({drag.Origin, drag.Direction});
    if (point)
    {
        Vector3 offset = *point - drag.GrabPoint;
        // 丸め誤差で、選択していない軸が動かないようにする。
        if (drag.IsAxis)
        {
            offset = drag.Direction * offset.Dot(drag.Direction);
        }
        else
        {
            offset -= drag.Direction * offset.Dot(drag.Direction);
        }
        offset = SnapPosition(offset, m_IsSnapXZ, m_IsSnapY);
        drag.PreviewPosition = drag.Origin + offset;
    }

    // 有効な位置が求まらない間は、最後に表示した位置を残す。
    const Vector3 position = drag.PreviewPosition;
    SceneObjectDefinition preview = *object;
    preview.InitialTransform = definition.GetObjectWorldTransform(*object);
    preview.InitialTransform.SetPosition(position);
    drawer.DrawCollider(MakePreviewCollider(preview), kPreviewColor);
    drawer.DrawCross(position, m_GridSpacing * 0.15f, kPreviewColor);
    DrawTranslationGizmo(drawer, position, camera, GetGizmoLength(position, camera, pointer.Width, pointer.Height));
    if (!isReleased) return;

    const bool hasMoved = position != drag.Origin;
    m_ObjectDrag.reset();
    if (hasMoved)
    {
        preview.InitialTransform = object->InitialTransform;
        definition.SetObjectWorldPosition(preview, position);
        std::string error;
        editor.UpdateObject(preview, error);
        editor.SetMessage(error);
    }
}

bool ScenePlacementTool::IsSelectableCollider(const Collider& collider)
{
    // 有効状態にかかわらず、選択に使うのは本体と地形の形状だけ。
    return collider.shape != ColliderShape::None &&
        (collider.type == ColliderType::Body || collider.type == ColliderType::Stage);
}

std::optional<BoundingBoxOBB> ScenePlacementTool::GetModelSelectionBounds(const ObjectBase& object)
{
    BoundingBoxAABB localBounds;
    Matrix modelWorld;
    if (!object.GetEditorModelBounds(localBounds, modelWorld)) return std::nullopt;

    // モデルの外枠を物体の回転軸に合わせる。
    const Vector3 size = localBounds.Max - localBounds.Min;
    const DirectX::BoundingBox localBox{(localBounds.Min + localBounds.Max) * 0.5f, size * 0.5f};
    const Transform transform = object.GetWorldTransform();
    const Matrix rotation = transform.GetRotationMatrix();
    DirectX::BoundingBox alignedBox;
    localBox.Transform(alignedBox, modelWorld * rotation.Transpose());
    const Vector3 center = Vector3::Transform(alignedBox.Center, rotation);
    const Vector3 alignedSize = Vector3(alignedBox.Extents) * 2.0f;
    return SetOBB(transform.GetRotation(), center, alignedSize.x, alignedSize.y, alignedSize.z);
}
