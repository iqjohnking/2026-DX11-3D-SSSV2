#pragma once

#include <string>

class Game;
class SceneEditor;

/// particles.json の編集窓。左でエフェクトを選び、右で構成する発射元の増減と数値を編集する。
/// 発射元の数値は同じ定義で作った世界の発射元へすぐ反映し、Save でファイルへ書く。
namespace ImGui_ParticleEffects
{
    /// 窓を開いて前面に出す。
    void Open();
    /// 試し再生は主役の位置と向きで行う。主役がいなければ再生できない。
    void Draw(SceneEditor& editor, Game& game);
    bool IsModified();
    /// 編集稿を particles.json へ書く。設定窓の「全部保存」も使う。
    bool Save(std::string& message);
    void StopPreview();
}
