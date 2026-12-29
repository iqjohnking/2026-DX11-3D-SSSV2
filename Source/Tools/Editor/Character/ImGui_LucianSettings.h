#pragma once

#include <functional>
#include <string>

class LucianSettingsEditor;
class LucianCharacter;
class SceneEditor;

/// Debug 専用の Lucian 設定画面。編集中の値を扱い、揺れと走行時の傾きはその場で反映する。
/// 数値の頁は Settings 窓が、動作・アニメーション・ブレンドは Action Editor が呼ぶ。
namespace ImGui_LucianSettings
{
    /// lucian.json の戦闘まわりを主題ごとに分けた頁。編集稿は三頁で一つ。
    enum class CombatPage { Footsteps, LockOn, HitInvincibility, JustEvade };
    /// player は場に主役がいなければ nullptr。すぐ効く項目だけを player へ適用する。
    void DrawCombat(SceneEditor& editor, LucianCharacter* player, CombatPage page);
    void DrawAppearance(SceneEditor& editor);
    void DrawDrone(SceneEditor& editor);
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
    /// 戦闘まわりの編集稿を保存する。「全部保存」も使う。
    bool SaveCombat(std::string& message);
    /// 主役の現在値を保存する。「全部保存」が使う。
    bool SaveAfterimage(LucianCharacter& character, std::string& message);
    bool SaveSwordTrail(LucianCharacter& character, std::string& message);
    bool SaveSecondaryMotion(LucianCharacter& character, std::string& message);
    /// 戦闘まわりの編集稿で選べる、particles.json のエフェクト名を渡す。書き換えても未保存の変更とは扱わない。
    void VisitEffectNames(const std::function<void(std::string& effectName)>& visit);
}
