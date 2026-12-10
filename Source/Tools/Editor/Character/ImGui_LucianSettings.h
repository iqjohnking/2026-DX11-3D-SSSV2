#pragma once

class LucianSettingsEditor;
class LucianCharacter;
class SceneEditor;

/// Debug 専用の Lucian 設定画面。編集中の値を扱い、揺れと走行時の傾きはその場で反映する。
namespace ImGui_LucianSettings
{
    // 分頁（Lucian Editor の分頁の順）
    void DrawCombat(SceneEditor& editor);
    void DrawAppearance(SceneEditor& editor);
    void DrawActions(LucianSettingsEditor& editor, LucianCharacter& character);
    void DrawAnimations(LucianSettingsEditor& editor, LucianCharacter& character);
    void DrawAfterimage(LucianCharacter& character);
    /// 剣の軌跡の屈折をその場で調整し、Save で sword_trails.json の該当項目を保存する。
    void DrawSwordTrail(LucianCharacter& character);
    /// スカート・耳の揺れと走行時の傾きを即時に反映する。Save で lucian.json の該当項目を保存する。
    void DrawSecondaryMotion(LucianCharacter& character);

    // 未保存の問い合わせと頁の要求
    bool IsCombatModified();
    bool IsAfterimageModified();
    /// 剣の軌跡の屈折設定に未保存の変更があれば true。
    bool IsSwordTrailModified();
    bool IsSecondaryMotionModified();
    void RequestJustEvadeFocus();
}
