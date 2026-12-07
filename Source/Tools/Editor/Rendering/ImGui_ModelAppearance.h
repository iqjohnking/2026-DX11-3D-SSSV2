#pragma once

struct SceneObjectAppearanceSettings;
struct OutlineSettings;
struct CameraInteractionSettings;
struct AlphaDitherParams;
/// オブジェクトごとに保存する Tint と、種類ごとに共有する Outline の入力欄を描く。
namespace ImGui_ModelAppearance
{
    bool Draw(SceneObjectAppearanceSettings& appearance);
    bool DrawOutline(OutlineSettings& outline);
    bool DrawCameraDistanceFade(const char* label, CameraInteractionSettings& settings,
        const AlphaDitherParams& defaults);
}
