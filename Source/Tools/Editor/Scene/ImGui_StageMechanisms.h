#pragma once

#include <string>
#include <vector>

#include "Tools/Editor/ImGui_GameSettings.h"

struct SceneObjectDefinition;
class SceneEditor;

/// ステージの発動条件と扉の設定を SceneEditor の編集中の配置へ反映する。演出ファイル（assets/cutscene）は Cutscene Editor 窓で編集する。
namespace ImGui_StageMechanisms
{
    void AddRule(SceneEditor& editor);
    void DrawRule(SceneEditor& editor);
    /// assets/cutscene にある演出の id（ファイル名）。
    std::vector<std::string> ListCutscenes();
    /// Cutscene Editor を開いて前に出す。id を渡すとその演出を選ぶ。
    void OpenCutscene(const std::string& id = {});
    void DrawCutsceneEditor(SceneEditor& editor);
    /// 未保存の演出を設定窓の「全部保存」に載せる。
    void AddUnsaved(std::vector<ImGui_GameSettings::UnsavedItem>& items);
    bool DrawDoor(SceneObjectDefinition& object, SceneEditor& editor);
    void DrawPlatformConversion(SceneEditor& editor, const SceneObjectDefinition& object);
}
