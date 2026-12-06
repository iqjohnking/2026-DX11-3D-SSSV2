#pragma once

struct SceneObjectDefinition;
class SceneEditor;

namespace ImGui_StageMechanisms
{
    void AddRule(SceneEditor& editor);
    void AddCutscene(SceneEditor& editor);
    void DrawRule(SceneEditor& editor);
    void DrawCutscene(SceneEditor& editor);
    bool DrawDoor(SceneObjectDefinition& object, SceneEditor& editor);
    void DrawPlatformConversion(SceneEditor& editor, const SceneObjectDefinition& object);
}
