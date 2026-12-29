#pragma once

#include <functional>
#include <string>
#include <vector>

struct SceneObjectDefinition;
struct SceneDefinition;
class SceneEditor;
class SceneDefinitionApplier;

/// ステージの発動条件と扉の設定を SceneEditor の編集中の配置へ反映する。演出ファイル（cutscene_*.json）は Cutscene Editor 窓で編集する。
namespace ImGui_StageMechanisms
{
    void AddRule(SceneEditor& editor);
    void DrawRule(SceneEditor& editor);
    /// cutscene_*.json にある演出の id（ファイル名）。
    std::vector<std::string> ListCutscenes(const SceneDefinition& stage);
    /// Cutscene Editor を開いて前に出す。id を渡すとその演出を選ぶ。
    void OpenCutscene(const std::string& id = {});
    void DrawMarkers(SceneEditor& editor);
    void DrawCutsceneEditor(SceneEditor& editor, const SceneDefinitionApplier& objects);
    bool DrawDoor(SceneObjectDefinition& object, SceneEditor& editor);
    void DrawPlatformConversion(SceneEditor& editor, const SceneObjectDefinition& object);
    /// 開いた演出の下書きにある、particles.json のエフェクト名をすべて渡す。書き換えても未保存の変更とは扱わない。
    void VisitEffectNames(const std::function<void(std::string& effectName)>& visit);
}
