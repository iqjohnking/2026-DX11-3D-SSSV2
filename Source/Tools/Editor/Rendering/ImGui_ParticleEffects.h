#pragma once

class PlayableCharacterBase;
class SceneEditor;

/// particles.json の編集頁。発射元の数値を変えると、同じ定義で作った世界の発射元へすぐ反映し、Save でファイルへ書く。
namespace ImGui_ParticleEffects
{
    /// player は試し再生の位置と向き。いなければ再生できない。
    void Draw(SceneEditor& editor, const PlayableCharacterBase* player);
    bool IsModified();
    void StopPreview();
}
