#pragma once

class CameraManager;
class SceneBase;
class SceneEditor;

namespace ImGui_CameraDebug
{
    // 遊戯カメラの編集は editor の選択を生効中の profile へ移して Inspector で行う。
    void Draw(CameraManager* manager, SceneBase* scene, SceneEditor& editor);
}
