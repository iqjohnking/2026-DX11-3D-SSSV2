#pragma once

struct SceneObjectAppearanceSettings;
struct OutlineSettings;
// オブジェクトごとに保存する Tint と、種類ごとに共有する Outline の入力欄を描く。
namespace ImGui_ModelAppearance
{
    bool Draw(SceneObjectAppearanceSettings& appearance);
    bool DrawOutline(OutlineSettings& outline);
}
