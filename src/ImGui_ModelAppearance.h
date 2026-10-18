#pragma once

struct SceneObjectAppearanceSettings;
// 物件ごとに保存する Tint と Outline の入力欄を描く。
namespace ImGui_ModelAppearance
{
    bool Draw(SceneObjectAppearanceSettings& appearance);
}
