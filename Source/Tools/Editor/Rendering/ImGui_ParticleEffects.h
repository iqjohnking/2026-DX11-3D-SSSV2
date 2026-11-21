#pragma once

class PlayableCharacterBase;
class SceneEditor;

// particles.json の編集頁。層の数値を変えると、同じ層で作った世界の発射元へすぐ反映し、Save でファイルへ書く。
namespace ImGui_ParticleEffects
{
    bool IsModified();
    // player は試し再生の位置と向き。いなければ再生できない。
    void Draw(SceneEditor& editor, const PlayableCharacterBase* player);
}
