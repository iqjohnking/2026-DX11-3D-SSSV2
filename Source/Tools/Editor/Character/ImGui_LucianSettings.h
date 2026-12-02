#pragma once

class LucianSettingsEditor;
class LucianCharacter;
class SceneEditor;

// 編集稿だけを操作し、適用・保存は次の安全な更新位置へ予約する。
namespace ImGui_LucianSettings
{
    void DrawActions(LucianSettingsEditor& editor, LucianCharacter& character);
    void DrawAfterimage(LucianCharacter& character);
    void DrawAnimations(LucianSettingsEditor& editor, LucianCharacter& character);
    // スカートと耳の揺れ。値は即時に反映し、Save で lucian.json の該当項目だけを書く。
    void DrawBody(LucianCharacter& character);
    bool IsBodyModified();
    bool IsAfterimageModified();
    void DrawCombat(SceneEditor& editor);
    void DrawAppearance(SceneEditor& editor);
    bool IsCombatModified();
    void RequestJustEvadeFocus();
}
