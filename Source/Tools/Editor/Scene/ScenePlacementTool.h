#pragma once

#include <optional>
#include "Scene/Definition/SceneDefinition.h"

class Camera;
class InputActions;
class SceneDefinitionApplier;
class SceneEditor;

// 編集稿を変えるのはクリック時だけ。プレビューは世界へ登録しない。
class ScenePlacementTool final
{
public:
    void Reset();
    void BeginPlacement(SceneObjectType type, int buildingIndex = 1);
    void DrawControls(SceneEditor& editor);
    void UpdateAndDraw(SceneEditor& editor, const SceneDefinitionApplier& objects,
        const Camera& camera, const InputActions& input, float width, float height);
    // 上端の列に出す現在の操作名と、左クリックで起きることの説明。
    const char* GetOperationName() const;
    const char* GetClickHint() const;
    // 放置・移動の途中か。Reset で選択へ戻せる。
    bool IsPlacingOrMoving() const { return m_Operation != Operation::Select; }

private:
    enum class Operation { Select, Place, Move };
    DirectX::SimpleMath::Vector3 SnapPosition(DirectX::SimpleMath::Vector3 position) const;
    Operation m_Operation = Operation::Select;
    SceneObjectDefinition m_Template;
    std::string m_MovingId;
    float m_GridSpacing = 1.0f;
    float m_BaseHeight = 0.0f;
    bool m_IsSnapEnabled = true;
    bool m_IsGridVisible = true;
};
