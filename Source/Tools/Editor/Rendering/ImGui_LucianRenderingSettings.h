#pragma once

struct LucianRenderingSettings;
/// Lucian 共通の Face SDF と Alpha Dither の入力欄を描く。
namespace ImGui_LucianRenderingSettings
{
    bool Draw(LucianRenderingSettings& settings);
}
