#pragma once

/// 開発用。上端の列の Scenes メニュー。どの場面からでも、任意の場面か、関卡ファイルを選んだ GAME へ切り替える。
namespace ImGui_SceneSwitcher
{
    void DrawMenu();
    /// F1 の編集中に F7 が押されたとき、次の場面へ進む前の確認を開く。
    void RequestNextSceneConfirm();
    /// 確認が開いている間は true。同じキーをゲームと編集へ渡さないために見る。
    bool IsNextSceneConfirmOpen();
    void DrawNextSceneConfirm();
}
