#pragma once

class LucianSettingsEditor;
class LucianCharacter;

// 編集稿だけを操作し、適用・保存は次の安全な更新位置へ予約する。
namespace ImGui_LucianSettings
{
    void DrawActions(LucianSettingsEditor& editor, LucianCharacter& character);
    void DrawAnimations(LucianSettingsEditor& editor, LucianCharacter& character);
}
