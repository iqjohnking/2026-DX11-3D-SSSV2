#pragma once

#include <string>

class SceneEditor;

// ロック・演出・扉の Inspector。編集稿だけを変え、ステージは設定の版が変わった時に作り直す。
namespace ImGui_StageLocks
{
    void AddLock(SceneEditor& editor);
    void AddCutscene(SceneEditor& editor);
    void DrawLock(SceneEditor& editor);
    void DrawCutscene(SceneEditor& editor);
    void DrawDoor(SceneEditor& editor);
    // 床の Inspector に出す。扉なら扉へ跳び、そうでなければ扉にする。
    void DrawPlatformDoor(SceneEditor& editor, const std::string& objectId);
}
