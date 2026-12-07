#pragma once

class LucianSettingsEditor;
class LucianCharacter;
class SceneEditor;

// 編集稿だけを操作し、適用・保存は次の安全な更新位置へ予約する。
namespace ImGui_LucianSettings
{
    // 分頁（Lucian Editor の分頁の順）
    void DrawCombat(SceneEditor& editor);
    void DrawAppearance(SceneEditor& editor);
    void DrawActions(LucianSettingsEditor& editor, LucianCharacter& character);
    void DrawAnimations(LucianSettingsEditor& editor, LucianCharacter& character);
    void DrawAfterimage(LucianCharacter& character);
    // スカートと耳の揺れ。値は即時に反映し、Save で lucian.json の該当項目だけを書く。
    void DrawSecondaryMotion(LucianCharacter& character);

    // 未保存の問い合わせと頁の要求
    bool IsCombatModified();
    bool IsAfterimageModified();
    bool IsSecondaryMotionModified();
    void RequestJustEvadeFocus();
}
