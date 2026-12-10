#include "Tools/Debug/Gizmos/GizmoDrawer.h"

#include <imgui.h>

#include "Camera/Camera.h"

#include "Tools/Debug/Gizmos/CollisionDebugDrawer.h"

GizmoDrawer::GizmoDrawer(const Camera& camera, float width, float height)
    : m_Width(width), m_Height(height)
{
    if (width > 0.0f && height > 0.0f)
    {
        m_View = camera.GetViewMatrix();
        const Matrix projection = camera.GetProjectionMatrix(width / height);
        m_ViewProjection = m_View * projection;
        DirectX::BoundingFrustum::CreateFromMatrix(m_ViewFrustum, projection);
    }
}

void GizmoDrawer::DrawLine(const Vector3& start, const Vector3& end, std::uint32_t color, float thickness) const
{
    if (!ImGui::GetCurrentContext()) return;

    DirectX::SimpleMath::Vector2 screenStart, screenEnd;
    if (!CollisionDebugDrawer::ProjectLine({start, end}, m_ViewProjection, m_Width, m_Height, screenStart, screenEnd)) return;

    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    if (!drawList || !viewport) return;

    const ImVec2 origin{viewport->Pos.x + (viewport->Size.x - m_Width) * 0.5f,
        viewport->Pos.y + (viewport->Size.y - m_Height) * 0.5f};
    drawList->AddLine({origin.x + screenStart.x, origin.y + screenStart.y},
        {origin.x + screenEnd.x, origin.y + screenEnd.y}, color, thickness);
}

void GizmoDrawer::DrawCross(const Vector3& point, float halfSize, std::uint32_t color) const
{
    for (const Vector3& axis : {Vector3::UnitX, Vector3::UnitY, Vector3::UnitZ})
    {
        DrawLine(point - axis * halfSize, point + axis * halfSize, color);
    }
}

void GizmoDrawer::DrawLabel(const Vector3& point, const char* text, std::uint32_t color) const
{
    if (!ImGui::GetCurrentContext()) return;

    // 長さ 0 の線として投影し、視錐台の外なら描かない。
    DirectX::SimpleMath::Vector2 screen, unused;
    if (!CollisionDebugDrawer::ProjectLine({point, point}, m_ViewProjection, m_Width, m_Height, screen, unused)) return;

    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    if (!drawList || !viewport) return;

    const ImVec2 size = ImGui::CalcTextSize(text);
    const ImVec2 topLeft{viewport->Pos.x + (viewport->Size.x - m_Width) * 0.5f + screen.x - size.x * 0.5f,
        viewport->Pos.y + (viewport->Size.y - m_Height) * 0.5f + screen.y - size.y * 0.5f};
    drawList->AddRectFilled({topLeft.x - 3.0f, topLeft.y - 1.0f}, {topLeft.x + size.x + 3.0f, topLeft.y + size.y + 1.0f},
        IM_COL32(0, 0, 0, 180));
    drawList->AddText(topLeft, color, text);
}

void GizmoDrawer::DrawCollider(const Collider& collider, std::uint32_t color, float thickness) const
{
    for (const CollisionDebugLine& line : CollisionDebugDrawer::BuildLines(collider, m_ViewFrustum, m_View))
    {
        DrawLine(line.Start, line.End, color, thickness);
    }
}

void GizmoDrawer::DrawAABB(const BoundingBoxAABB& bounds, std::uint32_t color, float thickness) const
{
    for (const CollisionDebugLine& line : CollisionDebugDrawer::BuildLines(bounds))
    {
        DrawLine(line.Start, line.End, color, thickness);
    }
}

void GizmoDrawer::DrawOBB(const BoundingBoxOBB& bounds, std::uint32_t color, float thickness) const
{
    for (const CollisionDebugLine& line : CollisionDebugDrawer::BuildLines(bounds))
    {
        DrawLine(line.Start, line.End, color, thickness);
    }
}
