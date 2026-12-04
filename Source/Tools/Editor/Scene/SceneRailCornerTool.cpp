#include "Tools/Editor/Scene/SceneRailCornerTool.h"

#include <algorithm>
#include <cmath>

#include <imgui.h>

#include "Tools/Debug/Gizmos/GizmoDrawer.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/Editor/Scene/SceneViewportPointer.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr float kMinDistance = 0.05f;
    constexpr float kHandleRadius = 10.0f;
    constexpr int kCurveSegments = 16;

    Vector3 EvaluateCubic(const Vector3& start, const Vector3& controlA,
        const Vector3& controlB, const Vector3& end, float t)
    {
        const float u = 1.0f - t;
        return start * (u * u * u) + controlA * (3.0f * u * u * t) +
            controlB * (3.0f * u * t * t) + end * (t * t * t);
    }
}

// ===== 開始 =====

bool SceneRailCornerTool::Begin(const std::string& areaId, const std::string& pathId,
    const std::vector<Vector3>& points, std::size_t cornerIndex)
{
    if (cornerIndex == 0 || cornerIndex + 1 >= points.size()) return false;

    const Vector3& corner = points[cornerIndex];
    Vector3 entry = points[cornerIndex - 1] - corner;
    Vector3 exit = points[cornerIndex + 1] - corner;
    const float entryLength = entry.Length();
    const float exitLength = exit.Length();
    if (entryLength < kMinDistance * 2.0f || exitLength < kMinDistance * 2.0f) return false;

    const Vector2 entryXZ{entry.x, entry.z};
    const Vector2 exitXZ{exit.x, exit.z};
    const float dot = entryXZ.Dot(exitXZ) / (entryXZ.Length() * exitXZ.Length());
    if (std::abs(dot) > 0.999f) return false;

    m_Drag.reset();
    m_Corner = Corner{areaId, pathId, points, cornerIndex, entry / entryLength, exit / exitLength,
        entryLength * 0.9f, exitLength * 0.9f, entryLength * 0.25f, exitLength * 0.25f};
    return true;
}

// ===== 毎フレーム =====

void SceneRailCornerTool::UpdateAndDraw(const SceneEditor& editor, const GizmoDrawer& drawer,
    const SceneViewportPointer* pointer, bool isPressed, bool isReleased)
{
    if (!IsCurrent(editor))
    {
        Reset();
        return;
    }
    if (pointer && (ImGui::IsMouseDown(ImGuiMouseButton_Left) || isReleased))
    {
        UpdateHandle(*m_Corner, *pointer, isPressed, isReleased);
    }
    else
    {
        CancelDrag();
    }

    const Corner& corner = *m_Corner;
    const std::vector<Vector3> points = MakeRoundedPoints(corner);
    for (std::size_t i = 1; i < points.size(); ++i)
    {
        drawer.DrawLine(points[i - 1], points[i], IM_COL32(80, 240, 190, 255), 3.0f);
    }
    const Vector3& vertex = corner.Points[corner.Index];
    drawer.DrawLabel(vertex + corner.EntryAxis * corner.EntryDistance, "In", IM_COL32(80, 240, 190, 255));
    drawer.DrawLabel(vertex + corner.ExitAxis * corner.ExitDistance, "Out", IM_COL32(80, 240, 190, 255));
}

void SceneRailCornerTool::DrawControls(SceneEditor& editor)
{
    if (!m_Corner) return;
    if (!IsCurrent(editor))
    {
        Reset();
        return;
    }

    Corner& corner = *m_Corner;
    ImGui::SeparatorText("Round rail corner");
    ImGui::Text("Point %zu", corner.Index + 1);
    ImGui::TextWrapped("Drag the In / Out handles along the rail. Apply replaces this corner with sampled points.");
    ImGui::BeginDisabled(m_Drag.has_value());
    ImGui::DragFloat("Entry distance", &corner.EntryDistance, 0.05f, kMinDistance, corner.EntryLimit, "%.2f",
        ImGuiSliderFlags_AlwaysClamp);
    ImGui::DragFloat("Exit distance", &corner.ExitDistance, 0.05f, kMinDistance, corner.ExitLimit, "%.2f",
        ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::Button("Apply rounded corner"))
    {
        SceneDefinition next = editor.GetDefinition();
        next.RailPaths.at(corner.PathId) = MakeRoundedPoints(corner);
        std::string error;
        if (editor.SetDefinition(next, true, error))
        {
            Reset();
        }
        editor.SetMessage(error);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel corner"))
    {
        Reset();
    }
}

// ===== 終了 =====

void SceneRailCornerTool::CancelDrag()
{
    if (m_Corner && m_Drag)
    {
        float& distance = m_Drag->Target == Handle::Entry ? m_Corner->EntryDistance : m_Corner->ExitDistance;
        distance = m_Drag->OriginalDistance;
    }
    m_Drag.reset();
}

// ===== 細部 =====

bool SceneRailCornerTool::IsCurrent(const SceneEditor& editor) const
{
    if (!m_Corner) return false;

    const Corner& corner = *m_Corner;
    const EditorSelection& selection = editor.GetSelection();
    if (selection.Type != EditorSelection::Kind::Area || selection.Id != corner.AreaId) return false;

    const SceneDefinition& definition = editor.GetDefinition();
    const StageAreaDefinition* area = definition.FindArea(corner.AreaId);
    const auto path = definition.RailPaths.find(corner.PathId);
    return area && area->MovementSettings.Mode == AreaMovementMode::Rail && area->RailPathId == corner.PathId &&
        path != definition.RailPaths.end() && path->second == corner.Points;
}

std::vector<Vector3> SceneRailCornerTool::MakeRoundedPoints(const Corner& corner)
{
    const Vector3& vertex = corner.Points[corner.Index];
    const Vector3 start = vertex + corner.EntryAxis * corner.EntryDistance;
    const Vector3 end = vertex + corner.ExitAxis * corner.ExitDistance;
    // 角を制御点とする二次曲線を三次に変換し、出入りの接線を元の直線に合わせる。
    const Vector3 controlA = Vector3::Lerp(start, vertex, 2.0f / 3.0f);
    const Vector3 controlB = Vector3::Lerp(end, vertex, 2.0f / 3.0f);
    const auto vertexIterator = corner.Points.cbegin() + static_cast<std::ptrdiff_t>(corner.Index);
    std::vector<Vector3> result(corner.Points.cbegin(), vertexIterator);
    // 読み込み時に近すぎる連続点が拒否されるため、微小な区間はまとめる。
    for (int segment = 0; segment <= kCurveSegments; ++segment)
    {
        const float t = static_cast<float>(segment) / kCurveSegments;
        const Vector3 point = EvaluateCubic(start, controlA, controlB, end, t);
        const Vector3 offset = point - result.back();
        const Vector3 nextOffset = corner.Points[corner.Index + 1] - point;
        if (offset.x * offset.x + offset.z * offset.z > 1.0e-6f &&
            nextOffset.x * nextOffset.x + nextOffset.z * nextOffset.z > 1.0e-6f)
        {
            result.push_back(point);
        }
    }
    result.insert(result.end(), vertexIterator + 1, corner.Points.cend());
    return result;
}

void SceneRailCornerTool::UpdateHandle(Corner& corner, const SceneViewportPointer& pointer, bool isPressed, bool isReleased)
{
    const Vector3& vertex = corner.Points[corner.Index];
    if (isPressed && !m_Drag)
    {
        const float entryHit = pointer.GetScreenDistanceSquared(vertex + corner.EntryAxis * corner.EntryDistance)
            .value_or(kHandleRadius * kHandleRadius + 1.0f);
        const float exitHit = pointer.GetScreenDistanceSquared(vertex + corner.ExitAxis * corner.ExitDistance)
            .value_or(kHandleRadius * kHandleRadius + 1.0f);
        const bool isEntry = entryHit <= exitHit;
        if (std::min(entryHit, exitHit) <= kHandleRadius * kHandleRadius)
        {
            const Vector3& axis = isEntry ? corner.EntryAxis : corner.ExitAxis;
            const float original = isEntry ? corner.EntryDistance : corner.ExitDistance;
            if (const std::optional<float> distance = pointer.GetAxisDistance(vertex, axis))
            {
                m_Drag = Drag{isEntry ? Handle::Entry : Handle::Exit, original - *distance, original};
            }
        }
    }
    if (!m_Drag) return;

    const bool isEntry = m_Drag->Target == Handle::Entry;
    const Vector3& axis = isEntry ? corner.EntryAxis : corner.ExitAxis;
    if (const std::optional<float> distance = pointer.GetAxisDistance(vertex, axis))
    {
        float& value = isEntry ? corner.EntryDistance : corner.ExitDistance;
        value = std::clamp(*distance + m_Drag->Offset, kMinDistance,
            isEntry ? corner.EntryLimit : corner.ExitLimit);
    }
    if (isReleased)
    {
        m_Drag.reset();
    }
}
