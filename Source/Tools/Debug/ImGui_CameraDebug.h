#pragma once

class CameraManager;
class SceneBase;
class SceneEditor;

/// カメラの現在値を表示し、有効なカメラプロファイルの編集へ誘導する。
namespace ImGui_CameraDebug
{
    /// 現在のカメラを表示する。ゲームプレイ用の設定を編集する場合は、使用中のプロファイルを Inspector で選ぶ。
    void Draw(CameraManager* manager, SceneBase* scene, SceneEditor& editor);
    /// F1 編集鏡頭の位置と操作感。F1 が ON の間だけ編集でき、ファイルには保存しない。Editor Preferences から描く。
    void DrawEditorCamera();
}
