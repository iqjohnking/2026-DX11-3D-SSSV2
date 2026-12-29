#pragma once

#include <string>

class Game;
class SceneEditor;

/// particles.json の編集窓。左でエフェクトを選び、右で構成する発射元の増減と数値を編集する。
/// 発射元の数値は同じ定義で作った世界の発射元へすぐ反映し、Save でファイルへ書く。
namespace ImGui_ParticleEffects
{
    /// 編集稿を残したまま窓を前面に出し、名前の指定があればその効果を選ぶ。
    void Open(const std::string& effectName = {});
    /// 試し再生は主役の位置と向きで行う。主役がいなければ再生できない。
    void Draw(SceneEditor& editor, Game& game);
    bool IsModified();
    void StopPreview();
}
