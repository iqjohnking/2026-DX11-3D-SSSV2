#pragma once

#include <optional>
#include "Scene/Definition/SceneDefinition.h"
#include "Tools/Editor/Scene/SceneRailCornerTool.h"

class Camera;
class InputActions;
class ObjectBase;
struct Collider;
class SceneDefinitionApplier;
class SceneEditor;
class GizmoDrawer;
struct SceneViewportPointer;

/// 配置・選択と、ビューポート上の編集操作を切り替える。
class ScenePlacementTool final
{
public:
    // ===== 開始 =====
    void BeginAreaPlacement();
    void SelectMoveTool() { m_Mode = Mode::Move; }
    void BeginPlacement(SceneObjectType type, int buildingIndex = 1);
    void BeginSelectionMove(const SceneEditor& editor);
    void BeginCopyPlacement(const SceneEditor& editor, const SceneObjectDefinition& object);
    bool BeginRailCorner(const std::string& areaId, const std::string& pathId,
        const std::vector<DirectX::SimpleMath::Vector3>& points, std::size_t cornerIndex);

    // ===== 毎フレーム =====
    void UpdateAndDraw(SceneEditor& editor, const SceneDefinitionApplier& objects,
        const Camera& camera, const InputActions& input, float width, float height);
    /// 配置全体の設定（模擬・格子・吸着）。左の Scene Contents に出す。
    void DrawControls(SceneEditor& editor);
    static DirectX::SimpleMath::Vector3 GetSelectionCenter(const SceneEditor& editor);
    bool CanSnapToGrid() const { return m_IsSnapXZ || m_IsSnapY; }
    void SnapSelectionToGrid(SceneEditor& editor) const;
    void DrawRailCornerControls(SceneEditor& editor);

    // ===== 終了 =====
    void Reset();

    // ===== 細部 =====
    /// 上部のメニューに出す現在の操作名。
    const char* GetOperationName() const;
    /// 現在の操作で使う左クリックやドラッグなどの案内。
    const char* GetClickHint() const;
    /// 上部のメニューで現在の操作を抜ける項目の名前。
    const char* GetCancelLabel() const;
    static bool IsSelectableCollider(const Collider& collider);
    static std::optional<BoundingBoxOBB> GetModelSelectionBounds(const ObjectBase& object);
    bool IsAreaSelectionEnabled() const { return m_IsAreaSelectionEnabled; }
    void SetAreaSelectionEnabled(bool isEnabled) { m_IsAreaSelectionEnabled = isEnabled; }
    /// 配置・移動・ドラッグ・レール編集のいずれかを実行中かを返す。Reset で選択に戻る。
    bool IsPlacingOrMoving() const { return m_Operation != Operation::Select || m_ObjectDrag.has_value() || m_RailCornerTool.IsActive(); }

private:
    enum class Operation { Select, Place, Move, PlaceArea };
    enum class Mode { Move, Rotate, Scale };
    Mode m_Mode = Mode::Move;
    std::optional<DirectX::SimpleMath::Vector3> m_AreaStart;
    bool m_IsSnapAngle = false;
    bool m_IsSnapScale = false;
    float m_AngleStep = 15.0f;
    float m_ScaleStep = 0.1f;
    struct ObjectDrag
    {
        std::vector<std::string> ObjectIds;
        DirectX::SimpleMath::Vector3 Origin;
        DirectX::SimpleMath::Vector3 GrabPoint;
        DirectX::SimpleMath::Vector3 PreviewPosition;
        DirectX::SimpleMath::Vector3 Direction;
        bool IsAxis;
        std::string AreaId;
        DirectX::SimpleMath::Vector2 StartCursor{};
        DirectX::SimpleMath::Vector2 Tangent{};
        float Length = 0.0f;
        int Axis = -1;
    };

    /// UpdateAndDraw の選択中の処理。
    void UpdateSelection(SceneEditor& editor, const SceneDefinitionApplier& objects, const Camera& camera,
        const GizmoDrawer& drawer, const SceneViewportPointer* pointer, const InputActions& input, float width, float height);
    void UpdateAreaPlacement(SceneEditor& editor, const GizmoDrawer& drawer, const SceneViewportPointer* pointer,
        const InputActions& input, float planeY);
    void UpdateRotationOrScale(SceneEditor& editor, const GizmoDrawer& drawer, const SceneViewportPointer& pointer, bool isReleased);
    void UpdateObjectDrag(SceneEditor& editor, const Camera& camera, const GizmoDrawer& drawer, const SceneViewportPointer& pointer, bool isReleased);
    DirectX::SimpleMath::Vector3 SnapPosition(DirectX::SimpleMath::Vector3 position, bool isSnapXZ, bool isSnapY) const;
    Operation m_Operation = Operation::Select;
    SceneObjectDefinition m_Template;
    std::optional<ObjectDrag> m_ObjectDrag;
    SceneRailCornerTool m_RailCornerTool;
    std::vector<std::string> m_MovingIds;
    float m_GridSpacing = 1.0f;
    float m_BaseHeight = 0.0f;
    bool m_IsAreaSelectionEnabled = false;
    bool m_IsSnapXZ = true;
    bool m_IsSnapY = false;
    bool m_IsGridVisible = true;
};
