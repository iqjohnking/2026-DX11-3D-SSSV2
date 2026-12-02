#pragma once

#include <optional>
#include "Scene/Definition/SceneDefinition.h"
#include "Tools/Editor/Scene/SceneRailCornerTool.h"

class Camera;
class InputActions;
class SceneDefinitionApplier;
class SceneEditor;
class GizmoDrawer;
struct SceneViewportPointer;

// 配置・選択と、ビューポート上の編集操作を切り替える。
class ScenePlacementTool final
{
public:
    void Reset();
    void BeginPlacement(SceneObjectType type, int buildingIndex = 1);
    void DrawControls(SceneEditor& editor);
    SceneRailCornerTool& GetRailCornerTool() { return m_RailCornerTool; }
    void UpdateAndDraw(SceneEditor& editor, const SceneDefinitionApplier& objects,
        const Camera& camera, const InputActions& input, float width, float height);
    // 上端の列に出す現在の操作名と、左クリックで起きることの説明。
    const char* GetOperationName() const;
    const char* GetClickHint() const;
    bool IsAreaSelectionEnabled() const { return m_IsAreaSelectionEnabled; }
    void SetAreaSelectionEnabled(bool isEnabled) { m_IsAreaSelectionEnabled = isEnabled; }
    // 放置・移動の途中か。Reset で選択へ戻せる。
    bool IsPlacingOrMoving() const { return m_Operation != Operation::Select || m_ObjectDrag.has_value() || m_RailCornerTool.IsActive(); }

private:
    enum class Operation { Select, Place, Move };
    enum class DragConstraint { Ground, Height };
    struct ObjectDrag
    {
        std::string ObjectId;
        DirectX::SimpleMath::Vector3 Origin;
        DirectX::SimpleMath::Vector3 GrabPoint;
        DragConstraint Constraint;
    };

    void UpdateSelection(SceneEditor& editor, const SceneDefinitionApplier& objects, const Camera& camera,
        const GizmoDrawer& drawer, const SceneViewportPointer* pointer, const InputActions& input);
    void BeginObjectDrag(const SceneObjectDefinition& object, const SceneViewportPointer& pointer, DragConstraint constraint);
    void UpdateObjectDrag(SceneEditor& editor, const GizmoDrawer& drawer, const SceneViewportPointer& pointer, bool isReleased);
    DirectX::SimpleMath::Vector3 SnapPosition(DirectX::SimpleMath::Vector3 position) const;
    Operation m_Operation = Operation::Select;
    SceneObjectDefinition m_Template;
    std::optional<ObjectDrag> m_ObjectDrag;
    SceneRailCornerTool m_RailCornerTool;
    std::string m_MovingId;
    float m_GridSpacing = 1.0f;
    float m_BaseHeight = 0.0f;
    bool m_IsAreaSelectionEnabled = false;
    bool m_IsSnapEnabled = true;
    bool m_IsGridVisible = true;
};
