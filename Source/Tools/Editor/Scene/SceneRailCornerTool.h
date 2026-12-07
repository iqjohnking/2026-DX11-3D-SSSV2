#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>
#include <SimpleMath.h>

class GizmoDrawer;
class SceneEditor;
struct SceneViewportPointer;

/// 一つの角を編集中だけ保持し、確定時に既存形式の経路点へ変換する。
class SceneRailCornerTool final
{
public:
    bool Begin(const std::string& areaId, const std::string& pathId,
        const std::vector<DirectX::SimpleMath::Vector3>& points, std::size_t cornerIndex);
    void Reset() { m_Drag.reset(); m_Corner.reset(); }
    bool IsActive() const { return m_Corner.has_value(); }
    void CancelDrag();
    void DrawControls(SceneEditor& editor);
    void UpdateAndDraw(const SceneEditor& editor, const GizmoDrawer& drawer,
        const SceneViewportPointer* pointer, bool isPressed, bool isReleased);

private:
    enum class Handle { Entry, Exit };

    struct Corner
    {
        std::string AreaId;
        std::string PathId;
        std::vector<DirectX::SimpleMath::Vector3> Points;
        std::size_t Index;
        DirectX::SimpleMath::Vector3 EntryAxis;
        DirectX::SimpleMath::Vector3 ExitAxis;
        float EntryLimit;
        float ExitLimit;
        float EntryDistance;
        float ExitDistance;
    };

    struct Drag
    {
        Handle Target;
        float Offset;
        float OriginalDistance;
    };

    static std::vector<DirectX::SimpleMath::Vector3> MakeRoundedPoints(const Corner& corner);
    bool IsCurrent(const SceneEditor& editor) const;
    void UpdateHandle(Corner& corner, const SceneViewportPointer& pointer, bool isPressed, bool isReleased);

    std::optional<Corner> m_Corner;
    std::optional<Drag> m_Drag;
};
