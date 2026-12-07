#pragma once

struct SceneObjectDefinition;
class SceneEditor;

/// ステージの発動条件、演出手順、扉の設定を SceneEditor の編集中の配置へ反映する。
namespace ImGui_StageMechanisms
{
    void AddRule(SceneEditor& editor);
    void AddCutscene(SceneEditor& editor);
    void DrawRule(SceneEditor& editor);
    void DrawCutscene(SceneEditor& editor);
    bool DrawDoor(SceneObjectDefinition& object, SceneEditor& editor);
    void DrawPlatformConversion(SceneEditor& editor, const SceneObjectDefinition& object);
}
