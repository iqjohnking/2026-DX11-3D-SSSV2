#pragma once

#include <string>
#include <vector>

struct SceneObjectDefinition;
class SceneEditor;

/// ステージの発動条件、演出ファイル（assets/cutscene）、扉の設定を SceneEditor の編集中の配置へ反映する。
namespace ImGui_StageMechanisms
{
    void AddRule(SceneEditor& editor);
    void AddCutscene(SceneEditor& editor);
    void DrawRule(SceneEditor& editor);
    void DrawCutscene(SceneEditor& editor);
    /// assets/cutscene にある演出の id（ファイル名）。
    std::vector<std::string> ListCutscenes();
    bool DrawDoor(SceneObjectDefinition& object, SceneEditor& editor);
    void DrawPlatformConversion(SceneEditor& editor, const SceneObjectDefinition& object);
}
