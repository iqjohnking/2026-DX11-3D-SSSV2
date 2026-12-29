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

    struct HandleHit
    {
        int Axis = -1;
        Vector3 Point{};
        Vector3 Direction{};
        Vector2 Tangent{};
        bool IsAxis = false;
    };

    // 描画した線分と同じ投影で判定する。真横から見た回転環でもつかめる。
    std::optional<HandleHit> DrawRotationHandles(const GizmoDrawer& drawer, const Vector3& center,
        float radius, bool canTilt, const SceneViewportPointer* pointer)
    {
        constexpr int kSegments = 72;
        std::optional<HandleHit> hit;
        float closest = kAxisPickRadius * kAxisPickRadius;
        for (int axis = 0; axis < 3; ++axis)
        {
            if (!canTilt && axis != 1) continue;
            const Vector3 u = kAxes[(axis + 1) % 3].Direction * radius;
            const Vector3 v = kAxes[(axis + 2) % 3].Direction * radius;
            Vector3 a = center + u;
            for (int i = 1; i <= kSegments; ++i)
            {
                const float angle = DirectX::XM_2PI * static_cast<float>(i) / kSegments;
                const Vector3 b = center + u * std::cos(angle) + v * std::sin(angle);
                drawer.DrawLine(a, b, kAxes[axis].Color, 2.5f);
                Vector2 start;
                Vector2 end;
                if (pointer && CollisionDebugDrawer::ProjectLine({a, b}, pointer->ViewProjection,
                    pointer->Width, pointer->Height, start, end))
                {
                    Vector2 tangent = end - start;
                    const float lengthSquared = tangent.LengthSquared();
                    if (lengthSquared > 0.01f)
                    {
                        const float t = std::clamp((pointer->Cursor - start).Dot(tangent) / lengthSquared, 0.0f, 1.0f);
                        const float distance = (pointer->Cursor - start - tangent * t).LengthSquared();
                        if (distance < closest)
                        {
                            closest = distance;
                            tangent.Normalize();
                            hit = HandleHit{axis, a + (b - a) * t, kAxes[axis].Direction, tangent};
                        }
                    }
                }
                a = b;
            }
        }
        return hit;
    }

    std::optional<HandleHit> DrawScaleHandles(const GizmoDrawer& drawer, const Vector3& center, float length,
        const Matrix& rotation, bool isUniformOnly, const SceneViewportPointer* pointer)
    {
        const float size = length * 0.14f;
        const Vector3 halfSize(size * 0.5f);
        std::optional<HandleHit> hit;
        float closest = kAxisPickRadius * kAxisPickRadius * 2.0f;
        for (int axis = -1; axis < 3; ++axis)
        {
            const bool isCenter = axis == -1;
            const Vector3 direction = isCenter ? Vector3::Zero : Vector3::TransformNormal(kAxes[axis].Direction, rotation);
            const Vector3 tip = center + direction * length;
            const ImU32 color = isCenter ? IM_COL32_WHITE : kAxes[axis].Color;
            if (!isCenter)
            {
                drawer.DrawLine(center, tip, color, 3.0f);
                drawer.DrawLabel(tip + direction * (length * 0.17f), kAxes[axis].Label, color);
            }
            drawer.DrawAABB({tip - halfSize, tip + halfSize}, color);
            if (!pointer) continue;
            const auto distance = pointer->GetScreenDistanceSquared(tip);
            if (!distance || *distance >= closest) continue;
            if (isCenter)
            {
                return HandleHit{};
            }
            const auto point = pointer->GetAxisPointInView(center, direction);
            if (!point) continue;
            closest = *distance;
            hit = HandleHit{isUniformOnly ? -1 : axis, *point, direction};
        }
        return hit;
    }

    float GetRingAngle(const SceneViewportPointer& pointer, const Vector3& center, const Vector3& axis,
        const Vector3& grabPoint, const Vector2& movement, const Vector2& tangent)
    {
        if (tangent == Vector2::Zero)
        {
            if (const auto point = pointer.GetPlanePoint({center, axis}))
            {
                const Vector3 from = grabPoint - center;
                const Vector3 to = *point - center;
                return std::atan2(axis.Dot(from.Cross(to)), from.Dot(to));
            }
        }
        return movement.Dot(tangent) / kGizmoPixels;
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

    BoundingBoxAABB GetPreviewBounds(const SceneObjectDefinition& object)
    {
        const Vector3 position = object.InitialTransform.GetPosition();
        const Collider collider = MakePreviewCollider(object);
        BoundingBoxAABB bounds{position, position};
        const auto include = [&bounds](const Vector3& point)
        {
            bounds.Min = Vector3::Min(bounds.Min, point);
            bounds.Max = Vector3::Max(bounds.Max, point);
        };
        switch (collider.shape)
        {
        case ColliderShape::OBB:
        {
            const BoundingBoxOBB& box = collider.obb;
            const Vector3 x = box.AxisX * (box.LengthX * 0.5f);
            const Vector3 y = box.AxisY * (box.LengthY * 0.5f);
            const Vector3 z = box.AxisZ * (box.LengthZ * 0.5f);
            const Vector3 extent(std::abs(x.x) + std::abs(y.x) + std::abs(z.x),
                std::abs(x.y) + std::abs(y.y) + std::abs(z.y), std::abs(x.z) + std::abs(y.z) + std::abs(z.z));
            return {box.WorldCenter - extent, box.WorldCenter + extent};
        }
        case ColliderShape::Ramp:
            bounds = {collider.ramp.Vertices.front(), collider.ramp.Vertices.front()};
            for (const Vector3& vertex : collider.ramp.Vertices)
            {
                include(vertex);
            }
            break;
        case ColliderShape::Quad:
            for (const Vector3& corner : collider.quad.Corners)
            {
                include(corner);
            }
            break;
        case ColliderShape::Cylinder:
        {
            const Vector3 extent(collider.cylinder.Radius, collider.cylinder.Height * 0.5f, collider.cylinder.Radius);
            return {position - extent, position + extent};
        }
        default: break;
        }
        return bounds;
    }

    BoundingBoxAABB GetSelectionBounds(const SceneEditor& editor)
    {
        const SceneDefinition& definition = editor.GetDefinition();
        BoundingBoxAABB bounds;
        bool hasBounds = false;
        for (const std::string& id : editor.GetSelectedObjectIds())
        {
            const SceneObjectDefinition* object = definition.FindObject(id);
            if (!object) continue;
            SceneObjectDefinition preview = *object;
            preview.InitialTransform = definition.GetObjectWorldTransform(*object);
            const BoundingBoxAABB box = GetPreviewBounds(preview);
            bounds.Min = hasBounds ? Vector3::Min(bounds.Min, box.Min) : box.Min;
            bounds.Max = hasBounds ? Vector3::Max(bounds.Max, box.Max) : box.Max;
            hasBounds = true;
        }
        return bounds;
    }

    void DrawMovePreview(const SceneEditor& editor, const GizmoDrawer& drawer, const Vector3& offset, float spacing)
    {
        const SceneDefinition& definition = editor.GetDefinition();
        for (const std::string& id : editor.GetSelectedObjectIds())
        {
            const SceneObjectDefinition* object = definition.FindObject(id);
            if (!object) continue;
            SceneObjectDefinition preview = *object;
            preview.InitialTransform = definition.GetObjectWorldTransform(*object);
            const Vector3 position = preview.InitialTransform.GetPosition() + offset;
            preview.InitialTransform.SetPosition(position);
            drawer.DrawCollider(MakePreviewCollider(preview), kPreviewColor);
            drawer.DrawCross(position, spacing * 0.15f, kPreviewColor);
        }
    }
}

Vector3 ScenePlacementTool::GetSelectionCenter(const SceneEditor& editor)
{
    if (editor.GetSelection().Type == EditorSelection::Kind::Area)
    {
        if (const auto* area = editor.GetDefinition().FindArea(editor.GetSelection().Id))
        {
            return (area->Bounds.Min + area->Bounds.Max) * 0.5f;
        }
    }
    if (editor.GetSelectedObjectIds().size() == 1)
    {
        const SceneDefinition& definition = editor.GetDefinition();
        if (const SceneObjectDefinition* object = definition.FindObject(editor.GetSelection().Id))
        {
            return definition.GetObjectWorldTransform(*object).GetPosition();
        }
    }
    const BoundingBoxAABB bounds = GetSelectionBounds(editor);
    return (bounds.Min + bounds.Max) * 0.5f;
}

// ===== 開始 =====

void ScenePlacementTool::BeginAreaPlacement()
{
    Reset();
    m_Operation = Operation::PlaceArea;
}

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

    if (!io.WantCaptureKeyboard && !io.WantTextInput && !m_ObjectDrag && !m_AreaStart && !m_RailCornerTool.IsActive())
    {
        if (input.IsPressed(InputAction::EditorTogglePickTarget))
        {
            Reset();
            SetAreaSelectionEnabled(!IsAreaSelectionEnabled());
        }
        else if (input.IsPressed(InputAction::EditorScale) || input.IsPressed(InputAction::EditorRotate) ||
            input.IsPressed(InputAction::EditorMove))
        {
            Reset();
            m_Mode = Mode::Move;
            if (input.IsPressed(InputAction::EditorScale))
            {
                m_Mode = Mode::Scale;
            }
            else if (input.IsPressed(InputAction::EditorRotate))
            {
                m_Mode = Mode::Rotate;
            }
        }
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
    if (m_Operation == Operation::PlaceArea)
    {
        UpdateAreaPlacement(editor, drawer, pointer ? &*pointer : nullptr, input, planeY);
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

    const std::optional<Vector3> intersection = pointer->GetPlanePoint(planeY);
    if (!intersection) return;
    Vector3 position = SnapPosition(*intersection, m_IsSnapXZ, false);
    std::string error;
    if (m_Operation == Operation::Move)
    {
        if (m_MovingIds != editor.GetSelectedObjectIds())
        {
            Reset();
            return;
        }
        const Vector3 origin = GetSelectionCenter(editor);
        position.y = planeY + (origin.y - GetSelectionBounds(editor).Min.y);
        const Vector3 offset = position - origin;
        DrawMovePreview(editor, drawer, offset, m_GridSpacing);
        if (!input.IsPressed(InputAction::EditorSelect)) return;
        if (editor.TransformSelection(origin, offset, {}, 1.0f, error))
        {
            Reset();
        }
    }
    else
    {
        const SceneDefinition& definition = editor.GetDefinition();
        SceneObjectDefinition preview = m_Template;
        preview.InitialTransform = definition.GetObjectWorldTransform(m_Template);
        position.y = planeY + (preview.InitialTransform.GetPosition().y - GetPreviewBounds(preview).Min.y);
        preview.InitialTransform.SetPosition(position);
        drawer.DrawCollider(MakePreviewCollider(preview), kPreviewColor);
        drawer.DrawCross(position, m_GridSpacing * 0.15f, kPreviewColor);
        if (!input.IsPressed(InputAction::EditorSelect)) return;
        preview = m_Template;
        definition.SetObjectWorldPosition(preview, position);
        editor.PlaceObject(preview, error);
    }
    editor.SetMessage(error);
}

void ScenePlacementTool::UpdateAreaPlacement(SceneEditor& editor, const GizmoDrawer& drawer,
    const SceneViewportPointer* pointer, const InputActions& input, float planeY)
{
    const auto point = pointer ? pointer->GetPlanePoint(planeY) : std::nullopt;
    if (!point || !pointer)
    {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            m_AreaStart.reset();
        }
        return;
    }
    const Vector3 end = SnapPosition(*point, m_IsSnapXZ, false);
    drawer.DrawCross(end, m_GridSpacing * 0.2f, kPreviewColor);
    if (input.IsPressed(InputAction::EditorSelect))
    {
        m_AreaStart = end;
    }
    if (!m_AreaStart) return;
    BoundingBoxAABB bounds{Vector3::Min(*m_AreaStart, end), Vector3::Max(*m_AreaStart, end)};
    bounds.Min.y = planeY;
    bounds.Max.y = planeY + 6.0f;
    drawer.DrawAABB(bounds, kPreviewColor);
    // 配置面に半透明の底面を重ね、確定する範囲を示す。
    const std::array<Vector3, 4> corners{{bounds.Min, {bounds.Max.x, planeY, bounds.Min.z},
        {bounds.Max.x, planeY, bounds.Max.z}, {bounds.Min.x, planeY, bounds.Max.z}}};
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    std::array<ImVec2, 4> screen{};
    bool isVisible = true;
    for (std::size_t i = 0; i < corners.size(); ++i)
    {
        Vector2 p;
        Vector2 unused;
        if (!CollisionDebugDrawer::ProjectLine({corners[i], corners[i]}, pointer->ViewProjection,
            pointer->Width, pointer->Height, p, unused))
        {
            isVisible = false;
            break;
        }
        screen[i] = {p.x + viewport->Pos.x + (viewport->Size.x - pointer->Width) * 0.5f,
            p.y + viewport->Pos.y + (viewport->Size.y - pointer->Height) * 0.5f};
    }
    if (isVisible)
    {
        ImGui::GetBackgroundDrawList()->AddQuadFilled(screen[0], screen[1], screen[2], screen[3], IM_COL32(80, 240, 190, 55));
    }
    if (!ImGui::IsMouseReleased(ImGuiMouseButton_Left))
    {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            m_AreaStart.reset();
        }
        return;
    }
    m_AreaStart.reset();
    if (bounds.Max.x <= bounds.Min.x || bounds.Max.z <= bounds.Min.z)
    {
        editor.SetMessage("Drag across both X and Z to create an area.");
        return;
    }
    Reset();
    m_Mode = Mode::Move;
    editor.AddArea(bounds);
}

void ScenePlacementTool::DrawControls(SceneEditor& editor)
{
    const auto button = [this](const char* label, Mode mode)
    {
        const bool isActive = m_Mode == mode && m_Operation == Operation::Select;
        if (isActive)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        }
        if (ImGui::Button(label))
        {
            Reset();
            m_Mode = mode;
        }
        if (isActive)
        {
            ImGui::PopStyleColor();
        }
    };
    button("1 Scale", Mode::Scale);
    ImGui::SameLine();
    button("2 Rotate", Mode::Rotate);
    ImGui::SameLine();
    button("3 Move", Mode::Move);
    if (editor.GetSelection().Type == EditorSelection::Kind::Area && m_Mode == Mode::Rotate)
    {
        ImGui::TextDisabled("Areas support Move and Scale only.");
    }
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
    ImGui::TextDisabled("WASD / left stick move; Q/E / LT/RT height; Ctrl: 5x");
    ImGui::TextDisabled("Hold RMB / IJKL / right stick to look");
    ImGui::Checkbox("Show placement grid", &m_IsGridVisible);
    ImGui::Checkbox("Snap XZ", &m_IsSnapXZ);
    ImGui_SettingsBar::SameLineIfFits("Snap Y      ");
    ImGui::Checkbox("Snap Y", &m_IsSnapY);
    ImGui::SetItemTooltip("Snap the placement plane and vertical drag distance to the grid.");
    if (ImGui::TreeNode("Placement options"))
    {
        ImGui::Checkbox("Snap angle", &m_IsSnapAngle);
        ImGui::DragFloat("Angle step (deg)", &m_AngleStep, 1.0f, 1.0f, 180.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::Checkbox("Snap scale", &m_IsSnapScale);
        ImGui::DragFloat("Scale step", &m_ScaleStep, 0.01f, 0.01f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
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
    const float selectedBaseHeight = selected ? GetSelectionBounds(editor).Min.y : 0.0f;
    ImGui::BeginDisabled(!selected || !editor.IsEnabled());
    if (ImGui::Button("Move selected with mouse") && selected)
    {
        Reset();
        m_MovingIds = editor.GetSelectedObjectIds();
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
        const Vector3 origin = GetSelectionCenter(editor);
        const Vector3 position = SnapPosition(origin, isXZ || isXYZ, isY || isXYZ);
        std::string error;
        editor.TransformSelection(origin, position - origin, {}, 1.0f, error);
        editor.SetMessage(error);
    }
    ImGui::EndDisabled();
    if (editor.GetSelectedObjectIds().size() > 1) return;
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
    m_AreaStart.reset();
    m_MovingIds.clear();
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
    if (m_ObjectDrag) return m_ObjectDrag->AreaId.empty() ? "DRAG OBJECT" : "DRAG AREA";
    if (m_RailCornerTool.IsActive()) return "ROUND RAIL";
    switch (m_Operation)
    {
    case Operation::PlaceArea: return "PLACE AREA";
    case Operation::Select:
        if (m_Mode == Mode::Scale) return "SCALE";
        if (m_Mode == Mode::Rotate) return "ROTATE";
        return "MOVE";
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
    case Operation::PlaceArea: return "Drag LMB: draw area / Esc: cancel";
    case Operation::Select:
        return m_IsAreaSelectionEnabled ? "LMB: select area / drag handle | 4: pick objects" :
            "LMB: select object / drag handle | 4: pick areas";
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
    const EditorSelection& selection = editor.GetSelection();
    const SceneDefinition& definition = editor.GetDefinition();
    const SceneObjectDefinition* object = selection.Type == EditorSelection::Kind::Object ?
        definition.FindObject(selection.Id) : nullptr;
    const StageAreaDefinition* area = selection.Type == EditorSelection::Kind::Area ?
        definition.FindArea(selection.Id) : nullptr;
    const bool hasTarget = m_IsAreaSelectionEnabled ? area != nullptr : object != nullptr;
    const Vector3 origin = hasTarget ? GetSelectionCenter(editor) : Vector3::Zero;
    const float length = GetGizmoLength(origin, camera, width, height);
    const bool isPressed = pointer && input.IsPressed(InputAction::EditorSelect);
    if (m_ObjectDrag)
    {
        const bool isReleased = ImGui::IsMouseReleased(ImGuiMouseButton_Left);
        if (!hasTarget || !pointer || (!isReleased && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) ||
            m_ObjectDrag->ObjectIds != editor.GetSelectedObjectIds() || m_ObjectDrag->Origin != origin ||
            (area && area->Id != m_ObjectDrag->AreaId))
        {
            m_ObjectDrag.reset();
            return;
        }
        if (ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left))
        {
            UpdateObjectDrag(editor, camera, drawer, *pointer, isReleased);
            return;
        }
        if (isReleased)
        {
            m_ObjectDrag.reset();
            return;
        }
    }
    if (hasTarget && length > 0.0f)
    {
        const SceneViewportPointer* pick = isPressed ? pointer : nullptr;
        std::optional<HandleHit> hit;
        if (m_Mode == Mode::Rotate && object)
        {
            hit = DrawRotationHandles(drawer, origin, length, editor.CanTiltSelection(), pick);
        }
        else if (m_Mode == Mode::Scale)
        {
            const bool isGroup = editor.GetSelectedObjectIds().size() > 1;
            Matrix rotation = Matrix::Identity;
            if (object && !isGroup)
            {
                rotation = definition.GetObjectWorldTransform(*object).GetRotationMatrix();
            }
            hit = DrawScaleHandles(drawer, origin, length, rotation, editor.RequiresUniformScale(), pick);
        }
        else if (m_Mode == Mode::Move)
        {
            DrawTranslationGizmo(drawer, origin, camera, length);
            if (pick)
            {
                if (const auto grab = FindGizmoGrab(*pick, origin, camera, length))
                {
                    hit = HandleHit{-1, grab->Point, grab->Direction};
                    hit->IsAxis = grab->IsAxis;
                }
            }
        }
        if (hit && pick)
        {
            ObjectDrag drag{};
            drag.ObjectIds = editor.GetSelectedObjectIds();
            if (area)
            {
                drag.AreaId = area->Id;
            }
            drag.Origin = origin;
            drag.PreviewPosition = origin;
            drag.GrabPoint = hit->Point;
            drag.Direction = hit->Direction;
            drag.IsAxis = hit->IsAxis;
            drag.Axis = hit->Axis;
            drag.Tangent = hit->Tangent;
            drag.Length = length;
            if (m_Mode == Mode::Rotate)
            {
                Vector3 ray = pick->Ray.EndPoint - pick->Ray.StartPoint;
                ray.Normalize();
                // 横からつかんだ場合は画面上の接線を使い、途中で計算方法を切り替えない。
                if (std::abs(hit->Direction.Dot(ray)) > 0.12f)
                {
                    const auto point = pick->GetPlanePoint({origin, hit->Direction});
                    if (point)
                    {
                        drag.GrabPoint = *point;
                        drag.Tangent = Vector2::Zero;
                    }
                }
            }
            drag.StartCursor = pick->Cursor;
            m_ObjectDrag = std::move(drag);
            return;
        }
    }
    if (!isPressed) return;
    if (m_IsAreaSelectionEnabled)
    {
        if (const StageAreaDefinition* picked = FindAreaAtCursor(definition, camera, pointer->Ray,
            pointer->Cursor, pointer->Width, pointer->Height))
        {
            editor.Select(EditorSelection::Kind::Area, picked->Id);
        }
        return;
    }
    const std::string id = FindObjectAtCursor(definition, objects, pointer->Ray);
    if (id.empty()) return;
    editor.Select(EditorSelection::Kind::Object, id);
}

void ScenePlacementTool::UpdateObjectDrag(SceneEditor& editor, const Camera& camera, const GizmoDrawer& drawer,
    const SceneViewportPointer& pointer, bool isReleased)
{
    ObjectDrag& drag = *m_ObjectDrag;
    const auto& definition = editor.GetDefinition();
    const auto* area = drag.AreaId.empty() ? nullptr : definition.FindArea(drag.AreaId);
    if (m_Mode != Mode::Move)
    {
        UpdateRotationOrScale(editor, drawer, pointer, isReleased);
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
    const Vector3 origin = drag.Origin;
    if (area)
    {
        const Vector3 delta = position - origin;
        drawer.DrawAABB({area->Bounds.Min + delta, area->Bounds.Max + delta}, kPreviewColor);
    }
    else
    {
        DrawMovePreview(editor, drawer, position - origin, m_GridSpacing);
    }
    DrawTranslationGizmo(drawer, position, camera, GetGizmoLength(position, camera, pointer.Width, pointer.Height));
    if (!isReleased) return;

    const bool hasMoved = position != drag.Origin;
    m_ObjectDrag.reset();
    if (hasMoved)
    {
        std::string error;
        if (area)
        {
            StageAreaDefinition edited = *area;
            edited.Bounds.Min += position - origin;
            edited.Bounds.Max += position - origin;
            editor.UpdateArea(edited, error);
        }
        else
        {
            editor.TransformSelection(origin, position - origin, {}, 1.0f, error);
        }
        editor.SetMessage(error);
    }
}

void ScenePlacementTool::UpdateRotationOrScale(SceneEditor& editor, const GizmoDrawer& drawer,
    const SceneViewportPointer& pointer, bool isReleased)
{
    const ObjectDrag& drag = *m_ObjectDrag;
    const auto& definition = editor.GetDefinition();
    const auto* area = drag.AreaId.empty() ? nullptr : definition.FindArea(drag.AreaId);
    const Vector2 movement = pointer.Cursor - drag.StartCursor;
    Vector3 rotation{};
    Vector3 scale = Vector3::One;
    float factor = 1.0f;
    if (m_Mode == Mode::Rotate)
    {
        float angle = GetRingAngle(pointer, drag.Origin, drag.Direction, drag.GrabPoint, movement, drag.Tangent);
        if (m_IsSnapAngle)
        {
            const float step = DirectX::XMConvertToRadians(m_AngleStep);
            angle = std::round(angle / step) * step;
        }
        rotation = drag.Direction * angle;
        DrawRotationHandles(drawer, drag.Origin, drag.Length, editor.CanTiltSelection(), nullptr);
        const Matrix turn = Matrix::CreateFromAxisAngle(drag.Direction, angle);
        const Vector3 radius = drag.GrabPoint - drag.Origin;
        drawer.DrawLine(drag.Origin, drag.GrabPoint, IM_COL32_WHITE);
        drawer.DrawLine(drag.Origin, drag.Origin + Vector3::TransformNormal(radius, turn), kPreviewColor);
        ImGui::SetTooltip("%.1f deg", DirectX::XMConvertToDegrees(angle));
    }
    else
    {
        float delta = (movement.x - movement.y) / kGizmoPixels;
        if (drag.Direction != Vector3::Zero)
        {
            const auto point = pointer.GetAxisPointInView(drag.Origin, drag.Direction);
            if (!point)
            {
                m_ObjectDrag.reset();
                return;
            }
            delta = (*point - drag.GrabPoint).Dot(drag.Direction) / drag.Length;
        }
        if (m_IsSnapScale)
        {
            delta = std::round(delta / m_ScaleStep) * m_ScaleStep;
        }
        factor = std::max(0.001f, 1.0f + delta);
        if (drag.Axis < 0)
        {
            scale *= factor;
        }
        else
        {
            scale += kAxes[drag.Axis].Direction * (factor - 1.0f);
            const auto* object = definition.FindObject(editor.GetSelection().Id);
            if (!area && object && object->Type == SceneObjectType::StageCylinder && drag.Axis != 1)
            {
                scale.x = scale.z = factor;
            }
        }
        ImGui::SetTooltip("x %.3f", factor);
    }
    // 値が変わらない操作は反映せず、未保存の印を付けない。
    const bool shouldApply = isReleased && (rotation != Vector3::Zero || scale != Vector3::One);
    std::string error;
    if (area)
    {
        StageAreaDefinition preview = *area;
        const Vector3 half = (area->Bounds.Max - area->Bounds.Min) * 0.5f * scale;
        preview.Bounds = {drag.Origin - half, drag.Origin + half};
        drawer.DrawAABB(preview.Bounds, kPreviewColor);
        if (shouldApply)
        {
            editor.UpdateArea(preview, error);
        }
    }
    else
    {
        Transform change;
        change.SetRotation(rotation);
        change.SetScale(scale);
        for (const std::string& id : drag.ObjectIds)
        {
            const auto* object = definition.FindObject(id);
            if (!object) continue;
            SceneObjectDefinition preview = *object;
            const Transform world = definition.GetObjectWorldTransform(*object);
            const Vector3 relative = world.GetPosition() - drag.Origin;
            preview.InitialTransform = Transform::Compose(world, change);
            preview.InitialTransform.SetPosition(drag.Origin + Vector3::TransformNormal(relative, change.GetMatrix()));
            preview.InitialTransform.SetScale(world.GetScale() * scale);
            drawer.DrawCollider(MakePreviewCollider(preview), kPreviewColor);
            const Vector3 position = preview.InitialTransform.GetPosition();
            drawer.DrawCross(position, drag.Length * 0.08f, kPreviewColor);
            const Vector3 forward = Vector3::TransformNormal(Vector3::UnitZ, preview.InitialTransform.GetRotationMatrix());
            drawer.DrawLine(position, position + forward * (drag.Length * 0.5f * scale.z), kPreviewColor);
        }
        if (shouldApply)
        {
            if (m_Mode == Mode::Scale && drag.Axis >= 0)
            {
                if (const auto* object = definition.FindObject(drag.ObjectIds.front()))
                {
                    SceneObjectDefinition edited = *object;
                    edited.InitialTransform.SetScale(edited.InitialTransform.GetScale() * scale);
                    editor.UpdateObject(edited, error);
                }
            }
            else
            {
                editor.TransformSelection(drag.Origin, {}, rotation, factor, error);
            }
        }
    }
    if (isReleased)
    {
        m_ObjectDrag.reset();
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
